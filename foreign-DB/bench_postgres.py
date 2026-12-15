"""
PostgreSQL counterpart benchmark matching foreign-DB/bench_db_vs_sqlite.cpp.

Runs the equivalent workload against a live PostgreSQL instance:
  - 2,000 rows x 3,500-byte BYTEA payload (~7-8 MB table)
  - Sequential bulk insert (single transaction)
  - Warm sequential scan (SELECT id, payload FROM bench ORDER BY id)
  - Warm random point lookups (10,000 prepared SELECT ... WHERE id = $1)
  - Random in-place updates (1,000 UPDATEs in single transaction)
  - Delete 1,000 + Reinsert 1,000 rows (space reclamation)

Usage:
  python foreign-DB/bench_postgres.py --dsn "postgresql://postgres:password@localhost:5432/postgres"
  # Or via environment variable:
  #   set PG_DSN=postgresql://postgres:password@localhost:5432/postgres
  #   python foreign-DB/bench_postgres.py
"""

from __future__ import annotations

import argparse
import os
import random
import statistics
import sys
import time
from typing import Callable

N_ITEMS = 2000
PAYLOAD_BYTES = 3500
N_HOT_LOOKUPS = 10000
N_UPDATES = 1000
N_RECLAIM = 1000
N_RUNS = 3


def load_pg_driver():
    try:
        import psycopg  # type: ignore

        return "psycopg", psycopg
    except ImportError:
        pass
    try:
        import psycopg2  # type: ignore

        return "psycopg2", psycopg2
    except ImportError:
        pass
    print(
        "ERROR: Neither 'psycopg' (v3) nor 'psycopg2' is installed.\n"
        "Install one inside your environment before running:\n"
        "  pip install psycopg[binary]",
        file=sys.stderr,
    )
    sys.exit(2)


def bench_median(fn: Callable[[], float], runs: int = N_RUNS) -> float:
    samples = [fn() for _ in range(runs)]
    return statistics.median(samples)


def run_suite(dsn: str, unlogged: bool = False) -> dict[str, float]:
    driver_name, drv = load_pg_driver()
    table_kind = "UNLOGGED TABLE" if unlogged else "TABLE"

    rng = random.Random(42)
    hot_ids = [rng.randint(1, N_ITEMS) for _ in range(N_HOT_LOOKUPS)]
    update_ids = [rng.randint(1, N_ITEMS) for _ in range(N_UPDATES)]

    base_payload = bytearray(b"\x5a" * PAYLOAD_BYTES)

    t_insert: list[float] = []
    t_scan: list[float] = []
    t_lookup: list[float] = []
    t_update: list[float] = []
    t_reclaim: list[float] = []

    conn = drv.connect(dsn)
    try:
        conn.autocommit = False
        cur = conn.cursor()

        for _ in range(N_RUNS):
            cur.execute("DROP TABLE IF EXISTS foreign_bench;")
            cur.execute(
                f"""
                CREATE {table_kind} foreign_bench (
                    id INTEGER PRIMARY KEY,
                    payload BYTEA NOT NULL
                );
                """
            )
            conn.commit()

            # 1. Sequential bulk insert (2,000 rows in single txn)
            rows = []
            for i in range(N_ITEMS):
                buf = bytearray(base_payload)
                buf[0:8] = i.to_bytes(8, "little")
                rows.append((i + 1, drv.Binary(bytes(buf)) if driver_name == "psycopg2" else bytes(buf)))

            t0 = time.perf_counter()
            if driver_name == "psycopg":
                with cur.copy("COPY foreign_bench (id, payload) FROM STDIN") as copy:
                    for r in rows:
                        copy.write_row(r)
            else:
                cur.executemany("INSERT INTO foreign_bench (id, payload) VALUES (%s, %s);", rows)
            conn.commit()
            t1 = time.perf_counter()
            t_insert.append((t1 - t0) * 1000.0)

            # 2. Warm sequential scan
            chk = 0
            s0 = time.perf_counter()
            cur.execute("SELECT id, payload FROM foreign_bench ORDER BY id;")
            for _, data in cur:
                b = bytes(data)
                chk += b[0] + b[-1]
            s1 = time.perf_counter()
            t_scan.append((s1 - s0) * 1000.0)

            # 3. Warm random lookups (10,000 point queries)
            if driver_name == "psycopg":
                cur.execute("PREPARE pg_get (INT) AS SELECT payload FROM foreign_bench WHERE id = $1;")
                l0 = time.perf_counter()
                for rid in hot_ids:
                    cur.execute("EXECUTE pg_get (%s);", (rid,))
                    row = cur.fetchone()
                    if row:
                        b = bytes(row[0])
                        chk += b[0] + b[1024]
                l1 = time.perf_counter()
                cur.execute("DEALLOCATE pg_get;")
            else:
                l0 = time.perf_counter()
                for rid in hot_ids:
                    cur.execute("SELECT payload FROM foreign_bench WHERE id = %s;", (rid,))
                    row = cur.fetchone()
                    if row:
                        b = bytes(row[0])
                        chk += b[0] + b[1024]
                l1 = time.perf_counter()
            conn.commit()
            t_lookup.append((l1 - l0) * 1000.0)

            # 4. Random updates (1,000 in single txn)
            upd_rows = []
            for k, rid in enumerate(update_ids):
                buf = bytearray(base_payload)
                buf[16:24] = (k + 999999).to_bytes(8, "little")
                upd_rows.append((drv.Binary(bytes(buf)) if driver_name == "psycopg2" else bytes(buf), rid))

            u0 = time.perf_counter()
            cur.executemany("UPDATE foreign_bench SET payload = %s WHERE id = %s;", upd_rows)
            conn.commit()
            u1 = time.perf_counter()
            t_update.append((u1 - u0) * 1000.0)

            # 5. Delete 1,000 + Reinsert 1,000
            re_rows = rows[:N_RECLAIM]
            d0 = time.perf_counter()
            cur.execute("DELETE FROM foreign_bench WHERE id <= %s;", (N_RECLAIM,))
            cur.executemany("INSERT INTO foreign_bench (id, payload) VALUES (%s, %s);", re_rows)
            conn.commit()
            d1 = time.perf_counter()
            t_reclaim.append((d1 - d0) * 1000.0)

        cur.execute("DROP TABLE IF EXISTS foreign_bench;")
        conn.commit()
    finally:
        conn.close()

    return {
        "insert_ms": statistics.median(t_insert),
        "scan_ms": statistics.median(t_scan),
        "lookup_ms": statistics.median(t_lookup),
        "update_ms": statistics.median(t_update),
        "reclaim_ms": statistics.median(t_reclaim),
    }


def main() -> None:
    parser = argparse.ArgumentParser(description="PostgreSQL benchmark matching custom DB & SQLite workloads.")
    parser.add_argument("--dsn", default=os.environ.get("PG_DSN", ""), help="PostgreSQL connection DSN")
    args = parser.parse_args()

    if not args.dsn:
        print(
            "PostgreSQL DSN not provided. Set PG_DSN or pass --dsn.\n"
            "Example: python foreign-DB/bench_postgres.py --dsn \"postgresql://postgres:postgres@localhost:5432/postgres\"",
            file=sys.stderr,
        )
        sys.exit(1)

    for unlogged in (False, True):
        mode = "PostgreSQL (UNLOGGED)" if unlogged else "PostgreSQL (WAL LOGGED)"
        res = run_suite(args.dsn, unlogged=unlogged)
        print(f"\n=== {mode} ===")
        print(f"Seq Insert 2,000:      {res['insert_ms']:.3f} ms")
        print(f"Warm Seq Scan 2,000:   {res['scan_ms']:.3f} ms")
        print(f"Warm Rand 10,000:      {res['lookup_ms']:.3f} ms")
        print(f"Rand Update 1,000:     {res['update_ms']:.3f} ms")
        print(f"Delete+Reinsert 1,000: {res['reclaim_ms']:.3f} ms")


if __name__ == "__main__":
    main()

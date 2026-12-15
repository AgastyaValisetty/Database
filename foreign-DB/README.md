# Foreign DB Comparison Benchmarks

This directory holds all external-database comparison harnesses (`SQLite` and `PostgreSQL`) so the core storage-engine codebase in `include/`, `src/`, and `tests/` remains completely untouched.

## Contents

- `bench_db_vs_sqlite.cpp`: C++20 benchmark linking directly against `../src/` (`database_lib`) and MSYS2 `libsqlite3`, running identical 4 KB-page-sized workloads (`N = 2,000`, `3,500`-byte payloads, `64`-page constrained pool vs `2,500`-page warm pool, median of 3 runs).
- `bench_postgres.py`: Python benchmark (`psycopg` v3 or `psycopg2`) implementing the equivalent SQL workload against a live PostgreSQL server (both `TABLE` WAL-logged and `UNLOGGED TABLE` modes).
- `run_benchmarks.ps1`: PowerShell helper that compiles `bench_db_vs_sqlite.cpp` with `-std=c++20 -O2`, runs the `db` vs `SQLite` suite, and optionally runs `bench_postgres.py` if `PG_DSN` or `-PgDsn` is set.

## Running

```powershell
# Run Custom DB vs SQLite
powershell -ExecutionPolicy Bypass -File foreign-DB\run_benchmarks.ps1

# Also run PostgreSQL once a PostgreSQL server + psycopg driver are available
powershell -ExecutionPolicy Bypass -File foreign-DB\run_benchmarks.ps1 -PgDsn "postgresql://postgres:your_password@localhost:5432/postgres"
```

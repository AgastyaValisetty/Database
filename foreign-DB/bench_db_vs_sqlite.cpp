#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <sqlite3.h>

#include "buffer/buffer_pool_manager.hpp"
#include "buffer/lru_replacer.hpp"
#include "buffer/page_guard.hpp"
#include "common/types.hpp"
#include "storage/bitmap_page.hpp"
#include "storage/disk_manager.hpp"
#include "storage/page.hpp"

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

constexpr std::size_t N_ITEMS = 2000;
constexpr std::size_t PAYLOAD_BYTES = 3500; // Fits cleanly in a single 4096-byte page in both engines
constexpr std::size_t LARGE_POOL_PAGES = 2500;
constexpr std::size_t SMALL_POOL_PAGES = 64;
constexpr std::size_t N_HOT_LOOKUPS = 10000;
constexpr std::size_t N_COLD_LOOKUPS = 5000;
constexpr std::size_t N_UPDATES = 1000;
constexpr std::size_t N_RECLAIM = 1000;
constexpr int N_RUNS = 3;

double ms_since(Clock::time_point t0, Clock::time_point t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    if (n % 2 == 1) return v[n / 2];
    return 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

void exec_sql(sqlite3* db, const char* sql) {
    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        std::string msg = err ? err : "unknown sqlite error";
        sqlite3_free(err);
        throw std::runtime_error(std::string("SQLite error on [") + sql + "]: " + msg);
    }
}

void print_row(const std::string& engine,
               const std::string& op,
               double med_ms,
               std::size_t ops,
               std::uint64_t checksum) {
    const double ops_per_sec = (med_ms > 0.0) ? (static_cast<double>(ops) * 1000.0 / med_ms) : 0.0;
    const double us_per_op = (ops > 0) ? (med_ms * 1000.0 / static_cast<double>(ops)) : 0.0;
    std::cout << std::left << std::setw(28) << engine
              << " | " << std::setw(34) << op
              << " | " << std::right << std::setw(9) << std::fixed << std::setprecision(3) << med_ms << " ms"
              << " | " << std::setw(10) << std::setprecision(1) << ops_per_sec << " ops/s"
              << " | " << std::setw(8) << std::setprecision(2) << us_per_op << " us/op"
              << " | chk=" << checksum << "\n";
}

// ============================================================================
// Part 1: Microbenchmarks of custom DB primitives
// ============================================================================
void run_microbenchmarks() {
    std::cout << "\n=== PART 1: Custom DB Component Microbenchmarks ===\n";

    // 1. BitmapPage full cycle (32,704 alloc + 32,704 dealloc)
    {
        std::vector<double> times;
        volatile std::uint64_t sink = 0;
        for (int r = 0; r < N_RUNS; ++r) {
            db::BitmapPage bm;
            std::uint32_t off = 0;
            auto t0 = Clock::now();
            for (std::uint32_t i = 0; i < db::BitmapPage::MAX_PAGES; ++i) {
                bm.allocate_page(off);
                sink += off;
            }
            for (std::uint32_t i = 0; i < db::BitmapPage::MAX_PAGES; ++i) {
                bm.deallocate_page(i);
            }
            auto t1 = Clock::now();
            times.push_back(ms_since(t0, t1));
        }
        print_row("db::BitmapPage", "Full 32,704 alloc+free cycle", median(times),
                  db::BitmapPage::MAX_PAGES * 2ULL, sink);
    }

    // 2. LRUReplacer 100k unpin/pin/victim ops (pool=1024)
    {
        constexpr std::size_t cap = 1024;
        constexpr std::size_t cycles = 100000;
        std::vector<double> times;
        volatile std::uint64_t sink = 0;
        for (int r = 0; r < N_RUNS; ++r) {
            db::LRUReplacer lru(cap);
            for (std::size_t i = 0; i < cap; ++i) {
                lru.unpin(static_cast<db::frame_id_t>(i));
            }
            auto t0 = Clock::now();
            for (std::size_t i = 0; i < cycles; ++i) {
                db::frame_id_t fid = db::INVALID_FRAME_ID;
                lru.victim(fid);
                lru.unpin(fid);
                sink += static_cast<std::uint64_t>(fid);
            }
            auto t1 = Clock::now();
            times.push_back(ms_since(t0, t1));
        }
        print_row("db::LRUReplacer", "100k victim+unpin cycles", median(times), cycles, sink);
    }

    // 3. Raw DiskManager allocate + write + read (2,000 pages)
    {
        const std::string path = "foreign-DB/tmp_disk_bench.db";
        std::vector<double> alloc_write_times;
        std::vector<double> read_times;
        std::vector<char> page_buf(db::PAGE_SIZE, 'Z');
        volatile std::uint64_t sink = 0;

        for (int r = 0; r < N_RUNS; ++r) {
            fs::remove(path);
            {
                db::DiskManager dm(path);
                auto t0 = Clock::now();
                for (std::size_t i = 0; i < N_ITEMS; ++i) {
                    db::page_id_t pid = dm.allocate_page();
                    std::memcpy(page_buf.data(), &i, sizeof(i));
                    dm.write_page(pid, page_buf.data());
                }
                auto t1 = Clock::now();
                alloc_write_times.push_back(ms_since(t0, t1));
            }
            {
                db::DiskManager dm(path);
                std::vector<char> rbuf(db::PAGE_SIZE, 0);
                auto t0 = Clock::now();
                for (std::size_t i = 1; i <= N_ITEMS; ++i) {
                    dm.read_page(static_cast<db::page_id_t>(i), rbuf.data());
                    sink += static_cast<unsigned char>(rbuf[0]);
                }
                auto t1 = Clock::now();
                read_times.push_back(ms_since(t0, t1));
            }
        }
        fs::remove(path);
        print_row("db::DiskManager", "Raw alloc+write 2,000x4KB", median(alloc_write_times), N_ITEMS, sink);
        print_row("db::DiskManager", "Raw read 2,000x4KB", median(read_times), N_ITEMS, sink);
    }
}

// ============================================================================
// Part 2: Custom DB Engine (BufferPoolManager + PageGuard + DiskManager)
// ============================================================================
struct BenchResults {
    double seq_write_large_ms = 0;
    double seq_write_small_ms = 0;
    double seq_scan_warm_ms = 0;
    double seq_scan_cold_64_ms = 0;
    double rand_read_warm_ms = 0;
    double rand_read_warm_txn_ms = 0;
    double rand_read_cold_64_ms = 0;
    double rand_update_64_ms = 0;
    double delete_reinsert_ms = 0;
    std::uint64_t file_bytes = 0;
    std::uint64_t checksum = 0;
};

BenchResults bench_custom_db(const std::vector<std::size_t>& hot_ids,
                             const std::vector<std::size_t>& cold_ids,
                             const std::vector<std::size_t>& update_ids) {
    const std::string db_path = "foreign-DB/tmp_custom_db.db";
    std::vector<char> payload(PAYLOAD_BYTES, 0x5A);

    std::vector<double> t_seq_write_large, t_seq_write_small, t_scan_warm, t_scan_cold,
        t_rand_warm, t_rand_cold, t_upd_cold, t_reclaim;
    std::uint64_t last_chk = 0;
    std::uint64_t last_size = 0;

    for (int run = 0; run < N_RUNS; ++run) {
        // 1a. Seq Allocate + Write + Flush (Large Pool = 2500)
        fs::remove(db_path);
        std::vector<db::page_id_t> pids(N_ITEMS);
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(LARGE_POOL_PAGES, &dm);
            auto t0 = Clock::now();
            for (std::size_t i = 0; i < N_ITEMS; ++i) {
                db::PageGuard g = bpm.new_page_guard(pids[i]);
                char* dst = g.get_data_mut();
                std::memcpy(dst, payload.data(), PAYLOAD_BYTES);
                std::memcpy(dst, &i, sizeof(i));
            }
            bpm.flush_all_pages();
            auto t1 = Clock::now();
            t_seq_write_large.push_back(ms_since(t0, t1));

            // 2. Warm Cache Sequential Scan (pool already holds all 2000 pages)
            std::uint64_t chk = 0;
            auto s0 = Clock::now();
            for (std::size_t i = 0; i < N_ITEMS; ++i) {
                db::PageGuard g = bpm.fetch_page_guard(pids[i]);
                const char* src = g.get_data();
                chk += static_cast<unsigned char>(src[0]) + static_cast<unsigned char>(src[PAYLOAD_BYTES - 1]);
            }
            auto s1 = Clock::now();
            t_scan_warm.push_back(ms_since(s0, s1));

            // 4. Warm Random Lookups (10,000 lookups, 100% RAM hit)
            auto r0 = Clock::now();
            for (std::size_t idx : hot_ids) {
                db::PageGuard g = bpm.fetch_page_guard(pids[idx]);
                const char* src = g.get_data();
                chk += static_cast<unsigned char>(src[0]) + static_cast<unsigned char>(src[1024]);
            }
            auto r1 = Clock::now();
            t_rand_warm.push_back(ms_since(r0, r1));
            last_chk = chk;
        }
        last_size = fs::file_size(db_path);

        // 3. Constrained-Cache Sequential Scan (Reopen DB with pool_size = 64)
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(SMALL_POOL_PAGES, &dm);
            std::uint64_t chk = 0;
            auto t0 = Clock::now();
            for (std::size_t i = 0; i < N_ITEMS; ++i) {
                db::PageGuard g = bpm.fetch_page_guard(pids[i]);
                const char* src = g.get_data();
                chk += static_cast<unsigned char>(src[0]) + static_cast<unsigned char>(src[PAYLOAD_BYTES - 1]);
            }
            auto t1 = Clock::now();
            t_scan_cold.push_back(ms_since(t0, t1));
            last_chk ^= chk;
        }

        // 5. Constrained-Cache Random Lookups (5,000 lookups, pool_size = 64)
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(SMALL_POOL_PAGES, &dm);
            std::uint64_t chk = 0;
            auto t0 = Clock::now();
            for (std::size_t idx : cold_ids) {
                db::PageGuard g = bpm.fetch_page_guard(pids[idx]);
                const char* src = g.get_data();
                chk += static_cast<unsigned char>(src[0]) + static_cast<unsigned char>(src[1024]);
            }
            auto t1 = Clock::now();
            t_rand_cold.push_back(ms_since(t0, t1));
            last_chk ^= chk;
        }

        // 6. Random In-Place Updates (1,000 updates, pool_size = 64 -> triggers dirty evictions)
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(SMALL_POOL_PAGES, &dm);
            auto t0 = Clock::now();
            for (std::size_t k = 0; k < update_ids.size(); ++k) {
                db::PageGuard g = bpm.fetch_page_guard(pids[update_ids[k]]);
                char* dst = g.get_data_mut();
                std::uint64_t tag = k + 999999ULL;
                std::memcpy(dst + 16, &tag, sizeof(tag));
            }
            bpm.flush_all_pages();
            auto t1 = Clock::now();
            t_upd_cold.push_back(ms_since(t0, t1));
        }

        // 7. Delete 1,000 pages + Reallocate/Write 1,000 pages
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(LARGE_POOL_PAGES, &dm);
            auto t0 = Clock::now();
            for (std::size_t i = 0; i < N_RECLAIM; ++i) {
                bpm.delete_page(pids[i]);
            }
            for (std::size_t i = 0; i < N_RECLAIM; ++i) {
                db::page_id_t new_pid = db::INVALID_PAGE_ID;
                db::PageGuard g = bpm.new_page_guard(new_pid);
                char* dst = g.get_data_mut();
                std::memcpy(dst, payload.data(), PAYLOAD_BYTES);
            }
            bpm.flush_all_pages();
            auto t1 = Clock::now();
            t_reclaim.push_back(ms_since(t0, t1));
        }

        // 1b. Seq Allocate + Write + Flush with Small Pool = 64
        fs::remove(db_path);
        {
            db::DiskManager dm(db_path);
            db::BufferPoolManager bpm(SMALL_POOL_PAGES, &dm);
            auto t0 = Clock::now();
            for (std::size_t i = 0; i < N_ITEMS; ++i) {
                db::page_id_t pid = db::INVALID_PAGE_ID;
                db::PageGuard g = bpm.new_page_guard(pid);
                char* dst = g.get_data_mut();
                std::memcpy(dst, payload.data(), PAYLOAD_BYTES);
                std::memcpy(dst, &i, sizeof(i));
            }
            bpm.flush_all_pages();
            auto t1 = Clock::now();
            t_seq_write_small.push_back(ms_since(t0, t1));
        }
    }

    fs::remove(db_path);
    BenchResults res;
    res.seq_write_large_ms = median(t_seq_write_large);
    res.seq_write_small_ms = median(t_seq_write_small);
    res.seq_scan_warm_ms = median(t_scan_warm);
    res.seq_scan_cold_64_ms = median(t_scan_cold);
    res.rand_read_warm_ms = median(t_rand_warm);
    res.rand_read_warm_txn_ms = res.rand_read_warm_ms;
    res.rand_read_cold_64_ms = median(t_rand_cold);
    res.rand_update_64_ms = median(t_upd_cold);
    res.delete_reinsert_ms = median(t_reclaim);
    res.file_bytes = last_size;
    res.checksum = last_chk;
    return res;
}

// ============================================================================
// Part 3: SQLite Benchmark (multiple durability modes)
// ============================================================================
BenchResults bench_sqlite(const std::string& label,
                          const char* journal_mode,
                          const char* sync_mode,
                          const std::vector<std::size_t>& hot_ids,
                          const std::vector<std::size_t>& cold_ids,
                          const std::vector<std::size_t>& update_ids) {
    const std::string db_path = "foreign-DB/tmp_sqlite_" + label + ".db";
    std::vector<char> payload(PAYLOAD_BYTES, 0x5A);

    std::vector<double> t_seq_write, t_scan_warm, t_scan_cold, t_rand_warm, t_rand_warm_txn, t_rand_cold, t_upd_cold, t_reclaim;
    std::uint64_t last_chk = 0;
    std::uint64_t last_size = 0;

    auto cleanup = [&]() {
        fs::remove(db_path);
        fs::remove(db_path + "-wal");
        fs::remove(db_path + "-shm");
        fs::remove(db_path + "-journal");
    };

    for (int run = 0; run < N_RUNS; ++run) {
        cleanup();

        // 1. Sequential Insert (2,000 rows in single transaction) + 2. Warm Scan + 4. Warm Random Lookup
        {
            sqlite3* conn = nullptr;
            if (sqlite3_open(db_path.c_str(), &conn) != SQLITE_OK) {
                throw std::runtime_error("sqlite3_open failed");
            }
            exec_sql(conn, "PRAGMA page_size = 4096;");
            exec_sql(conn, (std::string("PRAGMA journal_mode = ") + journal_mode + ";").c_str());
            exec_sql(conn, (std::string("PRAGMA synchronous = ") + sync_mode + ";").c_str());
            exec_sql(conn, "PRAGMA cache_size = 2500;");
            exec_sql(conn, "CREATE TABLE bench (id INTEGER PRIMARY KEY, payload BLOB NOT NULL);");

            sqlite3_stmt* ins_stmt = nullptr;
            sqlite3_prepare_v2(conn, "INSERT INTO bench(id, payload) VALUES (?1, ?2);", -1, &ins_stmt, nullptr);

            auto t0 = Clock::now();
            exec_sql(conn, "BEGIN IMMEDIATE;");
            for (std::size_t i = 0; i < N_ITEMS; ++i) {
                std::memcpy(payload.data(), &i, sizeof(i));
                sqlite3_bind_int64(ins_stmt, 1, static_cast<sqlite3_int64>(i + 1));
                sqlite3_bind_blob(ins_stmt, 2, payload.data(), static_cast<int>(PAYLOAD_BYTES), SQLITE_STATIC);
                if (sqlite3_step(ins_stmt) != SQLITE_DONE) throw std::runtime_error("insert step failed");
                sqlite3_reset(ins_stmt);
            }
            exec_sql(conn, "COMMIT;");
            auto t1 = Clock::now();
            t_seq_write.push_back(ms_since(t0, t1));
            sqlite3_finalize(ins_stmt);

            // 2. Warm Scan
            sqlite3_stmt* scan_stmt = nullptr;
            sqlite3_prepare_v2(conn, "SELECT id, payload FROM bench ORDER BY id;", -1, &scan_stmt, nullptr);
            std::uint64_t chk = 0;
            auto s0 = Clock::now();
            while (sqlite3_step(scan_stmt) == SQLITE_ROW) {
                const auto* ptr = static_cast<const unsigned char*>(sqlite3_column_blob(scan_stmt, 1));
                const int len = sqlite3_column_bytes(scan_stmt, 1);
                if (ptr && len > 0) {
                    chk += ptr[0] + ptr[len - 1];
                }
            }
            auto s1 = Clock::now();
            t_scan_warm.push_back(ms_since(s0, s1));
            sqlite3_finalize(scan_stmt);

            // 4a. Warm Random Lookups (10,000, autocommit per SELECT)
            sqlite3_stmt* get_stmt = nullptr;
            sqlite3_prepare_v2(conn, "SELECT payload FROM bench WHERE id = ?1;", -1, &get_stmt, nullptr);
            auto r0 = Clock::now();
            for (std::size_t idx : hot_ids) {
                sqlite3_bind_int64(get_stmt, 1, static_cast<sqlite3_int64>(idx + 1));
                if (sqlite3_step(get_stmt) == SQLITE_ROW) {
                    const auto* ptr = static_cast<const unsigned char*>(sqlite3_column_blob(get_stmt, 0));
                    if (ptr) chk += ptr[0] + ptr[1024];
                }
                sqlite3_reset(get_stmt);
            }
            auto r1 = Clock::now();
            t_rand_warm.push_back(ms_since(r0, r1));

            // 4b. Warm Random Lookups (10,000 inside single read transaction)
            std::uint64_t chk_txn = 0;
            auto rt0 = Clock::now();
            exec_sql(conn, "BEGIN;");
            for (std::size_t idx : hot_ids) {
                sqlite3_bind_int64(get_stmt, 1, static_cast<sqlite3_int64>(idx + 1));
                if (sqlite3_step(get_stmt) == SQLITE_ROW) {
                    const auto* ptr = static_cast<const unsigned char*>(sqlite3_column_blob(get_stmt, 0));
                    if (ptr) chk_txn += ptr[0] + ptr[1024];
                }
                sqlite3_reset(get_stmt);
            }
            exec_sql(conn, "COMMIT;");
            auto rt1 = Clock::now();
            t_rand_warm_txn.push_back(ms_since(rt0, rt1));
            if (chk_txn == 0) throw std::runtime_error("unexpected zero checksum");
            sqlite3_finalize(get_stmt);

            last_chk = chk;
            sqlite3_close(conn);
        }
        last_size = fs::file_size(db_path);

        // 3. Constrained-Cache Scan (cache_size = 64 pages, fresh connection)
        {
            sqlite3* conn = nullptr;
            sqlite3_open(db_path.c_str(), &conn);
            exec_sql(conn, (std::string("PRAGMA journal_mode = ") + journal_mode + ";").c_str());
            exec_sql(conn, (std::string("PRAGMA synchronous = ") + sync_mode + ";").c_str());
            exec_sql(conn, "PRAGMA cache_size = 64;");

            sqlite3_stmt* scan_stmt = nullptr;
            sqlite3_prepare_v2(conn, "SELECT id, payload FROM bench ORDER BY id;", -1, &scan_stmt, nullptr);
            std::uint64_t chk = 0;
            auto t0 = Clock::now();
            while (sqlite3_step(scan_stmt) == SQLITE_ROW) {
                const auto* ptr = static_cast<const unsigned char*>(sqlite3_column_blob(scan_stmt, 1));
                const int len = sqlite3_column_bytes(scan_stmt, 1);
                if (ptr && len > 0) chk += ptr[0] + ptr[len - 1];
            }
            auto t1 = Clock::now();
            t_scan_cold.push_back(ms_since(t0, t1));
            sqlite3_finalize(scan_stmt);
            sqlite3_close(conn);
            last_chk ^= chk;
        }

        // 5. Constrained-Cache Random Lookups (5,000 lookups, cache_size = 64 pages)
        {
            sqlite3* conn = nullptr;
            sqlite3_open(db_path.c_str(), &conn);
            exec_sql(conn, (std::string("PRAGMA journal_mode = ") + journal_mode + ";").c_str());
            exec_sql(conn, (std::string("PRAGMA synchronous = ") + sync_mode + ";").c_str());
            exec_sql(conn, "PRAGMA cache_size = 64;");

            sqlite3_stmt* get_stmt = nullptr;
            sqlite3_prepare_v2(conn, "SELECT payload FROM bench WHERE id = ?1;", -1, &get_stmt, nullptr);
            std::uint64_t chk = 0;
            auto t0 = Clock::now();
            for (std::size_t idx : cold_ids) {
                sqlite3_bind_int64(get_stmt, 1, static_cast<sqlite3_int64>(idx + 1));
                if (sqlite3_step(get_stmt) == SQLITE_ROW) {
                    const auto* ptr = static_cast<const unsigned char*>(sqlite3_column_blob(get_stmt, 0));
                    if (ptr) chk += ptr[0] + ptr[1024];
                }
                sqlite3_reset(get_stmt);
            }
            auto t1 = Clock::now();
            t_rand_cold.push_back(ms_since(t0, t1));
            sqlite3_finalize(get_stmt);
            sqlite3_close(conn);
            last_chk ^= chk;
        }

        // 6. Random In-Place Updates (1,000 updates, cache_size = 64 pages)
        {
            sqlite3* conn = nullptr;
            sqlite3_open(db_path.c_str(), &conn);
            exec_sql(conn, (std::string("PRAGMA journal_mode = ") + journal_mode + ";").c_str());
            exec_sql(conn, (std::string("PRAGMA synchronous = ") + sync_mode + ";").c_str());
            exec_sql(conn, "PRAGMA cache_size = 64;");

            sqlite3_stmt* upd_stmt = nullptr;
            sqlite3_prepare_v2(conn, "UPDATE bench SET payload = ?1 WHERE id = ?2;", -1, &upd_stmt, nullptr);

            auto t0 = Clock::now();
            exec_sql(conn, "BEGIN IMMEDIATE;");
            for (std::size_t k = 0; k < update_ids.size(); ++k) {
                std::uint64_t tag = k + 999999ULL;
                std::memcpy(payload.data() + 16, &tag, sizeof(tag));
                sqlite3_bind_blob(upd_stmt, 1, payload.data(), static_cast<int>(PAYLOAD_BYTES), SQLITE_STATIC);
                sqlite3_bind_int64(upd_stmt, 2, static_cast<sqlite3_int64>(update_ids[k] + 1));
                if (sqlite3_step(upd_stmt) != SQLITE_DONE) throw std::runtime_error("update step failed");
                sqlite3_reset(upd_stmt);
            }
            exec_sql(conn, "COMMIT;");
            auto t1 = Clock::now();
            t_upd_cold.push_back(ms_since(t0, t1));
            sqlite3_finalize(upd_stmt);
            sqlite3_close(conn);
        }

        // 7. Delete 1,000 rows + Reinsert 1,000 rows
        {
            sqlite3* conn = nullptr;
            sqlite3_open(db_path.c_str(), &conn);
            exec_sql(conn, (std::string("PRAGMA journal_mode = ") + journal_mode + ";").c_str());
            exec_sql(conn, (std::string("PRAGMA synchronous = ") + sync_mode + ";").c_str());
            exec_sql(conn, "PRAGMA cache_size = 2500;");

            sqlite3_stmt* ins_stmt = nullptr;
            sqlite3_prepare_v2(conn, "INSERT INTO bench(id, payload) VALUES (?1, ?2);", -1, &ins_stmt, nullptr);

            auto t0 = Clock::now();
            exec_sql(conn, "BEGIN IMMEDIATE;");
            exec_sql(conn, "DELETE FROM bench WHERE id <= 1000;");
            for (std::size_t i = 0; i < N_RECLAIM; ++i) {
                sqlite3_bind_int64(ins_stmt, 1, static_cast<sqlite3_int64>(i + 1));
                sqlite3_bind_blob(ins_stmt, 2, payload.data(), static_cast<int>(PAYLOAD_BYTES), SQLITE_STATIC);
                if (sqlite3_step(ins_stmt) != SQLITE_DONE) throw std::runtime_error("reinsert step failed");
                sqlite3_reset(ins_stmt);
            }
            exec_sql(conn, "COMMIT;");
            auto t1 = Clock::now();
            t_reclaim.push_back(ms_since(t0, t1));
            sqlite3_finalize(ins_stmt);
            sqlite3_close(conn);
        }
    }

    cleanup();
    BenchResults res;
    res.seq_write_large_ms = median(t_seq_write);
    res.seq_scan_warm_ms = median(t_scan_warm);
    res.seq_scan_cold_64_ms = median(t_scan_cold);
    res.rand_read_warm_ms = median(t_rand_warm);
    res.rand_read_warm_txn_ms = median(t_rand_warm_txn);
    res.rand_read_cold_64_ms = median(t_rand_cold);
    res.rand_update_64_ms = median(t_upd_cold);
    res.delete_reinsert_ms = median(t_reclaim);
    res.file_bytes = last_size;
    res.checksum = last_chk;
    return res;
}

} // namespace

int main() {
    std::cout << "Custom DB vs SQLite (" << sqlite3_libversion() << ") Head-to-Head Benchmark\n";
    std::cout << "Config: N_ITEMS=" << N_ITEMS << ", PAYLOAD=" << PAYLOAD_BYTES
              << " B, LARGE_POOL=" << LARGE_POOL_PAGES << " pages, SMALL_POOL="
              << SMALL_POOL_PAGES << " pages, RUNS=" << N_RUNS << " (median)\n";

    std::mt19937_64 rng(42);
    std::uniform_int_distribution<std::size_t> dist(0, N_ITEMS - 1);

    std::vector<std::size_t> hot_ids(N_HOT_LOOKUPS);
    for (auto& x : hot_ids) x = dist(rng);

    std::vector<std::size_t> cold_ids(N_COLD_LOOKUPS);
    for (auto& x : cold_ids) x = dist(rng);

    std::vector<std::size_t> update_ids(N_UPDATES);
    for (auto& x : update_ids) x = dist(rng);

    run_microbenchmarks();

    std::cout << "\n=== PART 2: Head-to-Head Engine Benchmarks ===\n";
    const auto db_res = bench_custom_db(hot_ids, cold_ids, update_ids);
    const auto sq_off = bench_sqlite("mem_off", "MEMORY", "OFF", hot_ids, cold_ids, update_ids);
    const auto sq_wal = bench_sqlite("wal_norm", "WAL", "NORMAL", hot_ids, cold_ids, update_ids);
    const auto sq_full = bench_sqlite("del_full", "DELETE", "FULL", hot_ids, cold_ids, update_ids);

    std::cout << "\nFile sizes on disk for 2,000 items:\n"
              << "  Custom DB (4KB pages):       " << db_res.file_bytes << " bytes\n"
              << "  SQLite (MEMORY/OFF):         " << sq_off.file_bytes << " bytes\n"
              << "  SQLite (WAL/NORMAL):         " << sq_wal.file_bytes << " bytes\n"
              << "  SQLite (DELETE/FULL):        " << sq_full.file_bytes << " bytes\n\n";

    auto show_group = [&](const std::string& op,
                          std::size_t count,
                          double db_ms,
                          double off_ms,
                          double wal_ms,
                          double full_ms) {
        print_row("Custom DB (db)", op, db_ms, count, db_res.checksum);
        print_row("SQLite (MEMORY/OFF)", op, off_ms, count, sq_off.checksum);
        print_row("SQLite (WAL/NORMAL)", op, wal_ms, count, sq_wal.checksum);
        print_row("SQLite (DELETE/FULL)", op, full_ms, count, sq_full.checksum);
        std::cout << std::string(105, '-') << "\n";
    };

    print_row("Custom DB (pool=64)", "Seq Alloc+Write 2,000", db_res.seq_write_small_ms, N_ITEMS, db_res.checksum);
    show_group("Seq Write/Insert 2,000", N_ITEMS,
               db_res.seq_write_large_ms, sq_off.seq_write_large_ms, sq_wal.seq_write_large_ms, sq_full.seq_write_large_ms);
    show_group("Warm Seq Scan 2,000", N_ITEMS,
               db_res.seq_scan_warm_ms, sq_off.seq_scan_warm_ms, sq_wal.seq_scan_warm_ms, sq_full.seq_scan_warm_ms);
    show_group("Constrained Scan (64pg)", N_ITEMS,
               db_res.seq_scan_cold_64_ms, sq_off.seq_scan_cold_64_ms, sq_wal.seq_scan_cold_64_ms, sq_full.seq_scan_cold_64_ms);
    show_group("Warm Rand Lookup 10,000 (auto)", N_HOT_LOOKUPS,
               db_res.rand_read_warm_ms, sq_off.rand_read_warm_ms, sq_wal.rand_read_warm_ms, sq_full.rand_read_warm_ms);
    show_group("Warm Rand Lookup 10,000 (txn)", N_HOT_LOOKUPS,
               db_res.rand_read_warm_ms, sq_off.rand_read_warm_txn_ms, sq_wal.rand_read_warm_txn_ms, sq_full.rand_read_warm_txn_ms);
    show_group("Constrained Rand (5,000,64p)", N_COLD_LOOKUPS,
               db_res.rand_read_cold_64_ms, sq_off.rand_read_cold_64_ms, sq_wal.rand_read_cold_64_ms, sq_full.rand_read_cold_64_ms);
    show_group("Rand Update 1,000 (64pg)", N_UPDATES,
               db_res.rand_update_64_ms, sq_off.rand_update_64_ms, sq_wal.rand_update_64_ms, sq_full.rand_update_64_ms);
    show_group("Delete+Reinsert 1,000", N_RECLAIM,
               db_res.delete_reinsert_ms, sq_off.delete_reinsert_ms, sq_wal.delete_reinsert_ms, sq_full.delete_reinsert_ms);

    return 0;
}

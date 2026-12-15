# Custom C++20 Database Storage Engine

A from-scratch relational database storage and buffer management engine written in **C++20**, currently implementing the **Disk/Bitmap Storage Layer** and **Buffer Pool / LRU Eviction / RAII PageGuard Layer**, alongside external comparison benchmarks in [`foreign-DB/`](foreign-DB/).

---

## 1. Progress So Far

### Architecture Overview

```mermaid
flowchart TD
    Caller["Upper Layers (Future: SlottedPage / B+Tree / Executor)"]
    PG["PageGuard (RAII pin + auto-dirty)"]
    BPM["BufferPoolManager (Fixed RAM Frame Pool)"]
    LRU["LRUReplacer (O(1) Unpinned Frame Tracker)"]
    Frames["Page[pool_size] (4 KB aligned buffers)"]
    DM["DiskManager (4 KB Binary Block I/O)"]
    BM["BitmapPage (Page 0 Free-Space Bitmap)"]
    Disk[("Database File (.db)")]

    Caller --> PG
    PG --> BPM
    BPM --> LRU
    BPM --> Frames
    BPM --> DM
    DM --> BM
    DM --> Disk
```

### Implemented Components

| Component | Files | Status | What It Does |
| :--- | :--- | :--- | :--- |
| **Core Types & Constants** | [`include/common/types.hpp`](include/common/types.hpp) | Done | Defines fixed-width aliases (`page_id_t`, `frame_id_t`, `PAGE_SIZE = 4096`), sentinels (`INVALID_PAGE_ID = -1`, `INVALID_FRAME_ID = -1`), and reserved future-phase aliases (`slot_id_t`, `txn_id_t`, `lsn_t`). |
| **Page Frame** | [`include/storage/page.hpp`](include/storage/page.hpp) | Done | Non-copyable 4 KB aligned payload (`alignas(std::max_align_t) char data_[4096]`) paired with RAM-only metadata (`page_id_`, `pin_count_`, `is_dirty_`). |
| **Bitmap Free-Space Allocator** | [`include/storage/bitmap_page.hpp`](include/storage/bitmap_page.hpp)<br>[`src/storage/bitmap_page.cpp`](src/storage/bitmap_page.cpp) | Done | 4 KB on-disk allocation bitmap (`static_assert(sizeof(BitmapPage) == 4096)`). Uses an 8-byte header (`page_allocated_`, `next_free_page_`) and `4,088` bitmap bytes tracking up to **32,704 pages** (~128 MB per bitmap). Supports circular wrap-around search and lowest-freed offset reuse. |
| **Disk Manager** | [`include/storage/disk_manager.hpp`](include/storage/disk_manager.hpp)<br>[`src/storage/disk_manager.cpp`](src/storage/disk_manager.cpp) | Done | Manages binary file I/O via `std::fstream`. Reserves **Page 0** for `BitmapPage` (loaded on startup, persisted on every `allocate_page` / `deallocate_page`). Reads past EOF return zero-filled 4 KB pages; `write_page` pushes stream buffers via `db_io_.flush()`. |
| **LRU Replacer** | [`include/buffer/lru_replacer.hpp`](include/buffer/lru_replacer.hpp)<br>[`src/buffer/lru_replacer.cpp`](src/buffer/lru_replacer.cpp) | Done | $O(1)$ eviction tracker built with `std::list<frame_id_t>` + `std::unordered_map` iterator index. Tracks unpinned frames (`front()` = MRU, `back()` = LRU) with idempotent `pin()` / `unpin()`, `victim()`, and bounds checking. |
| **Buffer Pool Manager** | [`include/buffer/buffer_pool_manager.hpp`](include/buffer/buffer_pool_manager.hpp)<br>[`src/buffer/buffer_pool_manager.cpp`](src/buffer/buffer_pool_manager.cpp) | Done *(note below)* | Manages a fixed-size `std::unique_ptr<Page[]>` RAM frame pool via `free_list_`, `page_table_`, and `LRUReplacer`. Implements `fetch_page`, `unpin_page`, `new_page`, `delete_page`, `flush_all_pages`, `fetch_page_guard`, and `new_page_guard`. *(Note: `flush_page(page_id_t)` is declared in the header and not yet defined.)* |
| **RAII PageGuard** | [`include/buffer/page_guard.hpp`](include/buffer/page_guard.hpp)<br>[`src/buffer/page_guard.cpp`](src/buffer/page_guard.cpp) | Done | Move-only RAII wrapper around `BufferPoolManager` pins. Automatically calls `unpin_page()` on scope exit, move-assignment, or manual `drop()`. Marks `is_dirty_ = true` automatically on `get_data_mut()` / `as_mut<T>()`, while keeping `get_data()` / `as<T>()` clean. |

### Unit Test Verification

Built with CMake + Ninja + GoogleTest v1.15.2 (`ctest --test-dir build --output-on-failure`):

- **`DiskManagerTest`**: 5/5 passed
- **`BitmapPageTest`**: 6/6 passed
- **`LRUReplacerTest`**: 5/5 passed
- **`BufferPoolManagerTest`**: 6/6 passed
- **`PageGuardTest`**: 5/5 passed
- **Total**: **27/27 tests passing (100%)**

### Roadmap (Not Yet Implemented)

- **Storage Layout**: `SlottedPage` for variable-length tuple storage (`slot_id_t` already reserved in `types.hpp`).
- **Indexing**: Disk-backed B+ Tree index over `BufferPoolManager` + `PageGuard`.
- **Execution Engine**: Catalog, table heap, SQL parser/planner, and Volcano/vectorized operators.
- **Durability & Concurrency**: Write-Ahead Logging (`lsn_t`), transactions (`txn_id_t`), and thread-safety/latching (`std::mutex` / reader-writer latches on `BufferPoolManager` and `Page`).

---

## 2. Benchmark Environment & Methodology

All external comparison code lives strictly in [`foreign-DB/`](foreign-DB/) without modifying any core engine files.

- **CPU**: 13th Gen Intel Core i7-13620H (10 cores / 16 logical processors)
- **RAM**: 15.63 GB
- **OS**: Windows 11 Home Single Language (10.0.26300)
- **Compiler**: `g++` 13.2.0 (MinGW-W64 UCRT64), `-std=c++20 -O2`
- **SQLite**: `libsqlite3` **3.54.1** (C API, compiled prepared statements)
- **PostgreSQL**: **Not measured on this host** — PostgreSQL server binaries (`postgres.exe` / `psql` / `libpq`) are not installed/running on this machine (only an inactive `D:\PostgreSQL\data` directory exists). A matching benchmark script is provided in [`foreign-DB/bench_postgres.py`](foreign-DB/bench_postgres.py) so it can be run as soon as a PostgreSQL server is available.

### Workload Design

To make the comparison across engines meaningful at the 4 KB page level:

- **Dataset**: `2,000` items, each carrying a **3,500-byte payload** (fits inside one 4,096-byte page in both the custom DB and SQLite with `PRAGMA page_size = 4096`).
  - Custom DB file size on disk: **8,196,096 bytes** (~7.82 MiB, 2,001 × 4 KB pages including Page 0 bitmap).
  - SQLite file size on disk: **8,220,672 bytes** (~7.84 MiB, across all tested modes).
- **Pool / Cache Sizes**:
  - **Warm Pool**: `2,500` pages (~10 MB RAM — holds the entire working set in memory).
  - **Constrained Pool**: `64` pages (256 KB RAM — forces continuous eviction and disk I/O across 2,000 pages).
- **Determinism & Integrity**: Deterministic PRNG (`std::mt19937_64(42)`), **median of 3 runs**, and byte checksum verification (`chk=3251565` matched identically across Custom DB and all SQLite configurations).
- **SQLite Modes Tested**:
  1. **`MEMORY / synchronous=OFF`**: Closest apples-to-apples baseline to Custom DB's current durability model (`std::fstream::flush()` pushes to the OS cache without `FlushFileBuffers` fsync or WAL).
  2. **`WAL / synchronous=NORMAL`**: Standard high-performance durable SQLite configuration.
  3. **`DELETE / synchronous=FULL`**: Out-of-the-box default rollback-journal ACID durability.

---

## 3. Speed Comparison Results

### Part A: Custom DB Component Microbenchmarks

| Component | Operation | Median Time | Throughput | Latency / Op |
| :--- | :--- | ---: | ---: | ---: |
| `db::BitmapPage` | Full `32,704` alloc + `32,704` free cycle | `0.175 ms` | `373,120,365 ops/s` | `<0.01 µs` |
| `db::LRUReplacer` | `100,000` `victim()` + `unpin()` cycles (`cap=1024`) | `6.165 ms` | `16,221,653 ops/s` | `0.06 µs` |
| `db::DiskManager` | Raw `allocate_page()` + `write_page()` (`2,000 × 4 KB`) | `9.113 ms` | `219,476 ops/s` | `4.56 µs` |
| `db::DiskManager` | Raw `read_page()` (`2,000 × 4 KB`) | `10.891 ms` | `183,640 ops/s` | `5.45 µs` |

### Part B: Head-to-Head Engine Comparison (`Custom DB` vs `SQLite 3.54.1` vs `PostgreSQL`)

> **PostgreSQL note:** Cells marked *"Not measured"* reflect that PostgreSQL binaries/server are not installed on this machine; run [`foreign-DB/bench_postgres.py`](foreign-DB/bench_postgres.py) against a live server to populate them.

| Operation | Custom DB (`db`) | SQLite (`MEMORY/OFF`) | SQLite (`WAL/NORMAL`) | SQLite (`DELETE/FULL`) | PostgreSQL |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Seq Alloc + Write (`2,000` items, `2,500`-pg pool)** | **13.592 ms**<br>`147,145 ops/s` (`6.80 µs`) | **9.457 ms**<br>`211,472 ops/s` (`4.73 µs`) | **41.390 ms**<br>`48,321 ops/s` (`20.69 µs`) | **23.221 ms**<br>`86,131 ops/s` (`11.61 µs`) | *Not measured*<br>*(no local server)* |
| **Seq Alloc + Write (`2,000` items, `64`-pg pool)** | **13.503 ms**<br>`148,117 ops/s` (`6.75 µs`) | — | — | — | — |
| **Warm Sequential Scan (`2,000` items, `2,500`-pg pool)** | **0.164 ms**<br>`12,232,416 ops/s` (`0.08 µs`) | **0.824 ms**<br>`2,428,069 ops/s` (`0.41 µs`) | **0.733 ms**<br>`2,727,769 ops/s` (`0.37 µs`) | **0.823 ms**<br>`2,429,248 ops/s` (`0.41 µs`) | *Not measured* |
| **Constrained Sequential Scan (`2,000` items, `64`-pg pool)** | **10.429 ms**<br>`191,775 ops/s` (`5.21 µs`) | **3.724 ms**<br>`536,999 ops/s` (`1.86 µs`) | **3.740 ms**<br>`534,817 ops/s` (`1.87 µs`) | **3.855 ms**<br>`518,820 ops/s` (`1.93 µs`) | *Not measured* |
| **Warm Random Lookup (`10,000` ops, `2,500`-pg pool, single txn)** | **1.017 ms**<br>`9,829,942 ops/s` (`0.10 µs`) | **4.789 ms**<br>`2,088,249 ops/s` (`0.48 µs`) | **3.849 ms**<br>`2,597,875 ops/s` (`0.38 µs`) | **4.453 ms**<br>`2,245,627 ops/s` (`0.45 µs`) | *Not measured* |
| **Warm Random Lookup (`10,000` ops, `2,500`-pg pool, autocommit)** | **1.017 ms**<br>`9,829,942 ops/s` (`0.10 µs`) | **88.287 ms**<br>`113,267 ops/s` (`8.83 µs`) | **13.139 ms**<br>`761,076 ops/s` (`1.31 µs`) | **86.202 ms**<br>`116,006 ops/s` (`8.62 µs`) | *Not measured* |
| **Constrained Random Lookup (`5,000` ops, `64`-pg pool)** | **31.195 ms**<br>`160,282 ops/s` (`6.24 µs`) | **55.504 ms**<br>`90,084 ops/s` (`11.10 µs`) | **20.703 ms**<br>`241,505 ops/s` (`4.14 µs`) | **58.420 ms**<br>`85,587 ops/s` (`11.68 µs`) | *Not measured* |
| **Random Updates (`1,000` ops, `64`-pg pool)** | **8.599 ms**<br>`116,291 ops/s` (`8.60 µs`) | **6.969 ms**<br>`143,495 ops/s` (`6.97 µs`) | **12.706 ms**<br>`78,702 ops/s` (`12.71 µs`) | **69.827 ms**<br>`14,321 ops/s` (`69.83 µs`) | *Not measured* |
| **Delete `1,000` + Reinsert `1,000` (Space Reclamation)** | **7.194 ms**<br>`139,011 ops/s` (`7.19 µs`) | **8.794 ms**<br>`113,714 ops/s` (`8.79 µs`) | **28.726 ms**<br>`34,812 ops/s` (`28.73 µs`) | **27.928 ms**<br>`35,807 ops/s` (`27.93 µs`) | *Not measured* |

---

## 4. Analysis: Why These Results Look Like This

### Where Custom DB Wins
1. **In-RAM Buffer Pool Hits (`4.5x–5.0x` faster scan, `3.8x–4.7x` faster random lookups vs SQLite in-txn)**:
   Once pages are resident in `BufferPoolManager`, `fetch_page_guard()` is a direct `std::unordered_map` frame lookup + pin increment + pointer return (`~100 ns/op`), bypassing SQL parsing, SQLite VDBE bytecode execution, B-tree traversal, and row decoding.
2. **Space Reclamation (`1.22x–3.99x` faster than SQLite)**:
   `delete_page` + `new_page_guard` flips bits directly in the 4 KB `BitmapPage` (`0.175 ms` for an entire `32,704`-page alloc/free cycle in memory) without B-tree node splits, merges, or freelist page chaining.

### Where SQLite Wins (and Concrete Bottlenecks Found in Custom DB)
1. **Constrained Scan (`10.429 ms` vs SQLite `3.724 ms`, `2.8x` slower)**:
   In [`src/storage/disk_manager.cpp`](src/storage/disk_manager.cpp), `DiskManager::read_page()` calls `get_file_size()` (`std::filesystem::file_size()`) before **every single 4 KB read**, issuing 2,000 extra Windows filesystem metadata syscalls (`GetFileAttributesExW`) during a 2,000-page scan. Caching the known file size in `DiskManager` would eliminate those syscalls.
2. **Sequential Allocate + Write (`13.592 ms` vs SQLite `MEMORY/OFF` `9.457 ms`, `1.44x` slower)**:
   Each new page currently incurs **3× write+flush amplification**:
   - `DiskManager::allocate_page()` writes and flushes **Page 0 (`BitmapPage`)** on every single allocation.
   - `BufferPoolManager::new_page()` immediately writes and flushes a **zero-filled 4 KB page** to disk before the caller even writes payload bytes.
   - Eviction or `flush_all_pages()` then writes and flushes the **modified 4 KB payload**.
   By contrast, SQLite batches dirty pages inside a transaction and writes each page once on commit.
3. **Important Architectural Caveat (Durability & Feature Scope)**:
   SQLite and PostgreSQL are full ACID engines: `WAL/NORMAL` and `DELETE/FULL` pay for crash-safe redo/undo logging, `fsync`/file-locking, B-tree indexing, and SQL execution. Custom DB does not yet perform `FlushFileBuffers` (`fsync`), WAL logging, or tuple/B-tree management—so its speed advantage on warm operations reflects its lean storage-layer scope, while its disk-bound gap highlights clear, fixable I/O amplification in `DiskManager` and `BufferPoolManager`.

---

## 5. Reproducing the Benchmarks

```powershell
# Run Custom DB vs SQLite benchmark
powershell -ExecutionPolicy Bypass -File foreign-DB\run_benchmarks.ps1

# Run with PostgreSQL once a PostgreSQL server + psycopg driver are available
powershell -ExecutionPolicy Bypass -File foreign-DB\run_benchmarks.ps1 -PgDsn "postgresql://postgres:password@localhost:5432/postgres"
```

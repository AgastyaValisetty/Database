#pragma once

#include <cstddef>
#include <fstream>
#include <string>

#include "common/types.hpp"
#include "storage/bitmap_page.hpp"
#include "storage/page.hpp"

namespace db {

class DiskManager {
public:
    static constexpr page_id_t BITMAP_PAGE_ID = 0;

    // Opens an existing database file or creates a new one
    explicit DiskManager(const std::string& db_file);
    ~DiskManager();

    // Prevent copying (a DiskManager owns an active OS file handle)
    DiskManager(const DiskManager&) = delete;
    DiskManager& operator=(const DiskManager&) = delete;

    // Core 4 KB block I/O
    void read_page(page_id_t page_id, char* page_data);
    void write_page(page_id_t page_id, const char* page_data);

    // Bitmap-backed page lifecycle
    page_id_t allocate_page();
    void deallocate_page(page_id_t page_id);

    // Helpers for tests and metadata inspection
    std::size_t get_file_size() const;
    uint32_t get_allocated_page_count() const;

private:
    BitmapPage* get_bitmap() {
        return reinterpret_cast<BitmapPage*>(bitmap_page_.get_data());
    }

    const BitmapPage* get_bitmap() const {
        return reinterpret_cast<const BitmapPage*>(bitmap_page_.get_data());
    }

    std::string file_name_;
    std::fstream db_io_;
    Page bitmap_page_;
};

}  // namespace db
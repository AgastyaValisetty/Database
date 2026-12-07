#include "storage/disk_manager.hpp"

#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace db {

DiskManager::DiskManager(const std::string& db_file) : file_name_(db_file) {
    // Try opening an existing file for binary read/write
    db_io_.open(file_name_, std::ios::binary | std::ios::in | std::ios::out);

    // If the file doesn't exist yet, create it and reopen in read/write mode
    if (!db_io_.is_open()) {
        db_io_.clear();
        db_io_.open(file_name_, std::ios::binary | std::ios::trunc | std::ios::out);
        db_io_.close();
        db_io_.open(file_name_, std::ios::binary | std::ios::in | std::ios::out);
    }

    if (!db_io_.is_open()) {
        throw std::runtime_error("Failed to open database file: " + file_name_);
    }

    // Initialize Page 0 on a brand-new database, or load the existing BitmapPage from disk
    if (get_file_size() == 0) {
        bitmap_page_.reset_memory();
        write_page(BITMAP_PAGE_ID, bitmap_page_.get_data());
    } else {
        read_page(BITMAP_PAGE_ID, bitmap_page_.get_data());
    }
}

DiskManager::~DiskManager() {
    if (db_io_.is_open()) {
        db_io_.flush();
        db_io_.close();
    }
}

void DiskManager::read_page(page_id_t page_id, char* page_data) {
    if (page_id < 0) {
        throw std::invalid_argument("Invalid page_id: must be non-negative");
    }

    const std::size_t offset = static_cast<std::size_t>(page_id) * PAGE_SIZE;

    // Reading past the end of the file returns a zeroed page
    if (offset >= get_file_size()) {
        std::memset(page_data, 0, PAGE_SIZE);
        return;
    }

    db_io_.clear();
    db_io_.seekg(static_cast<std::streamoff>(offset));
    db_io_.read(page_data, static_cast<std::streamsize>(PAGE_SIZE));

    if (db_io_.bad()) {
        throw std::runtime_error("I/O error while reading page " + std::to_string(page_id));
    }

    // If a partial page was read at EOF, zero-fill the remaining bytes
    const std::streamsize bytes_read = db_io_.gcount();
    if (bytes_read < static_cast<std::streamsize>(PAGE_SIZE)) {
        std::memset(page_data + bytes_read, 0, PAGE_SIZE - static_cast<std::size_t>(bytes_read));
        db_io_.clear();
    }
}

void DiskManager::write_page(page_id_t page_id, const char* page_data) {
    if (page_id < 0) {
        throw std::invalid_argument("Invalid page_id: must be non-negative");
    }

    const std::size_t offset = static_cast<std::size_t>(page_id) * PAGE_SIZE;

    db_io_.clear();
    db_io_.seekp(static_cast<std::streamoff>(offset));
    db_io_.write(page_data, static_cast<std::streamsize>(PAGE_SIZE));

    if (db_io_.bad()) {
        throw std::runtime_error("I/O error while writing page " + std::to_string(page_id));
    }

    // Push C++ stream buffer to the OS immediately
    db_io_.flush();
}

page_id_t DiskManager::allocate_page() {
    uint32_t bit_offset = 0;
    if (!get_bitmap()->allocate_page(bit_offset)) {
        return INVALID_PAGE_ID;
    }

    write_page(BITMAP_PAGE_ID, bitmap_page_.get_data());
    return static_cast<page_id_t>(bit_offset + 1);
}

void DiskManager::deallocate_page(page_id_t page_id) {
    if (page_id <= BITMAP_PAGE_ID) {
        throw std::invalid_argument("Cannot deallocate reserved bitmap page or negative page_id");
    }

    const uint32_t bit_offset = static_cast<uint32_t>(page_id - 1);
    if (!get_bitmap()->deallocate_page(bit_offset)) {
        throw std::invalid_argument("Page is out of bounds or already free: " +
                                    std::to_string(page_id));
    }

    write_page(BITMAP_PAGE_ID, bitmap_page_.get_data());
}

std::size_t DiskManager::get_file_size() const {
    std::error_code ec;
    const auto size = std::filesystem::file_size(file_name_, ec);
    return ec ? 0 : static_cast<std::size_t>(size);
}

uint32_t DiskManager::get_allocated_page_count() const {
    return get_bitmap()->get_allocated_count();
}

}  // namespace db
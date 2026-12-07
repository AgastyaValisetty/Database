#pragma once

#include<cstddef>
#include <cstdint>
#include "common/types.hpp"

namespace db {

class BitmapPage {
public:
    static constexpr std::size_t MAX_BITMAP_BYTES = PAGE_SIZE - 2 * sizeof(uint32_t); // Reserve space for the two 32-bit header fields. for header fields (page_allocated_ and next_free_page_offset_)
    static constexpr uint32_t MAX_PAGES = static_cast<uint32_t>(MAX_BITMAP_BYTES * 8); // Each bit represents a page, so max pages = max bytes * 8 bits/byte


    //allocate first free bit and writes its index (0.. MAX_PAGES-1)
    //returns false if bitmap is completely full (no free pages available)
    bool allocate_page(uint32_t& page_offset);

    //marks the bit at page_offset as free (0)
    //returns false if page_offset is out of bounds (>= MAX_PAGES)
    bool deallocate_page(uint32_t page_offset);

    //returns true if bit at page offset is free (0), false if allocated (1) or out of bounds
    bool is_page_free(uint32_t page_offset) const;

    //metadata helper stuff (boring shit)
    uint32_t get_allocated_count() const { return page_allocated_; }
    static constexpr uint32_t max_supported_size() {return MAX_PAGES; }

private:
    bool is_bit_free(uint32_t byte_index, uint8_t bit_index) const;

    //on-disk header (8 bytes total)
    uint32_t page_allocated_{0}; //number of pages allocated (1 byte)
    uint32_t next_free_page_{0}; //offset of next free page (1

    uint8_t bytes_[MAX_BITMAP_BYTES]{0}; //bitmap data (each bit represents a page, 0 = free, 1 = allocated)
};

static_assert(sizeof(BitmapPage) == PAGE_SIZE, "BitmapPage must be exactly PAGE_SIZE bytes");
}
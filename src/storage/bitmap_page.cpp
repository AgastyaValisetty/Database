#include "storage/bitmap_page.hpp"

namespace db {

bool BitmapPage::allocate_page(uint32_t& page_offset){
    if (page_allocated_ >= MAX_PAGES) {
        return false; // No free pages available
    }
    // Start searching from the next free page offset
    for (uint32_t i = 0; i < MAX_PAGES; ++i){
        const uint32_t candidate = (next_free_page_ + i) % MAX_PAGES; //wrap around to start of bitmap if we reach the end
        const uint32_t byte_index = candidate / 8;
        const uint8_t bit_index = static_cast<uint8_t>(candidate % 8);
        
        if (is_bit_free(byte_index, bit_index)) {
            bytes_[byte_index] |= static_cast<uint8_t>(1u << bit_index); // Mark the bit as allocated and yes |= does bitwise OR operation, ik, crazy shit 
            ++page_allocated_;
            page_offset = candidate;
            next_free_page_ = (candidate + 1) % MAX_PAGES; // Update next free page offset for future allocations
            return true;

        }
    }
    return false; // Should never reach here if page_allocated_ is accurate, hopefully...
}

bool BitmapPage::deallocate_page(uint32_t page_offset){
    if (page_offset >= MAX_PAGES) {
        return false; // Out of bounds
    }
    const uint32_t byte_index = page_offset / 8;
    const uint8_t bit_index = static_cast<uint8_t>(page_offset % 8);
    if (is_bit_free(byte_index, bit_index)) {
        return false; // Page is already free
    }

    bytes_[byte_index] &= static_cast<uint8_t>(~(1u << bit_index)); // Mark the bit as free, and yes &= does bitwise AND operation, ik, crazy shit indeed, my first time seeing that too 🐥🙏
    --page_allocated_;
    if (page_offset < next_free_page_) {
        next_free_page_ = page_offset; // Update next free page offset for future allocations
    }
    return true;
}

bool BitmapPage::is_page_free(uint32_t page_offset) const{
    if (page_offset >= MAX_PAGES) {
        return false; // Out of bounds
    }
    const uint32_t byte_index = page_offset/8;
    const uint8_t bit_index = static_cast<uint8_t>(page_offset % 8);
    return is_bit_free(byte_index, bit_index); //encapsulating the bit checking thing bcuz good code practice, no idea if it really makes a difference or not 😎 but sounds cool

}
bool BitmapPage::is_bit_free(uint32_t byte_index, uint8_t bit_index) const {
    return (bytes_[byte_index] & static_cast<uint8_t>(1u << bit_index)) == 0;
} //the encapsulated bit checking function, returns true if the bit is free (0), false if allocated (1), only writing it 2 times bcuz it sounds cooleer than writing only once

}
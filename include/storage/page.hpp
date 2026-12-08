#pragma once

#include <cstddef>
#include <cstring>

#include "common/types.hpp"

namespace db {
    class Page {
    public: 
        Page() {reset_memory();}
        ~Page() = default;

        // Prevent accidental copies of pages
        Page(const Page&) = delete; // default destructor is fine, but we don't want to allow copying of pages
        Page& operator=(const Page&) = delete; //disables copy assignment operator 😭🙏

        //Raw 4KB buffer  (ONLY THING TO BE READ/WRITTEN TO DISK)
        char* get_data() { return data_; }
        const char* get_data() const { return data_; }

        //In memory metadata getters
        page_id_t get_page_id() const { return page_id_; }
        int get_pin_count() const { return pin_count_; }
        bool is_dirty() const { return is_dirty_; }

        //In memory metadata setters
        void set_page_id(page_id_t page_id) { page_id_ = page_id; }
        void set_dirty(bool dirty) { is_dirty_ = dirty; }
        void set_pin_count(int pin_count) { pin_count_ = pin_count; }
        void increment_pin_count() { ++pin_count_; }
        void decrement_pin_count() { if(pin_count_ > 0) --pin_count_; }
        void reset_pin_count() { pin_count_ = 0; }
        //Zero out the 4KB payload
        void reset_memory() { std::memset(data_, 0, PAGE_SIZE); }

    private:
        //Aligned raw storage for 4KB disk page aka the actual shit to put in the disk 🐥🐥
        alignas(std::max_align_t) char data_[PAGE_SIZE]; //4KB Page Payload
        /*
        alignas also make ssure the data_ starts at a memory aligned address so that theres no random unexpected bs from the CPU
        */
        //RAM-only metadata (not persisted to disk)
        page_id_t page_id_{INVALID_PAGE_ID}; //Unique ID of this page on disk
        int pin_count_{0}; //Number of threads currently using this page
        bool is_dirty_{false}; //True if page has been modified since last disk write
    };
}
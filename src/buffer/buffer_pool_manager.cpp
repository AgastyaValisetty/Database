#include "common/types.hpp"
#include "buffer/lru_replacer.hpp"
#include "buffer/buffer_pool_manager.hpp"
#include "buffer/page_guard.hpp"
#include <stdexcept>

namespace db {
BufferPoolManager::BufferPoolManager(std::size_t pool_size, DiskManager* disk_manager)
    : pool_size_(pool_size),
      disk_manager_(disk_manager),
      pages_(std::make_unique<Page[]>(pool_size)),
      replacer_(pool_size) {
        if(pool_size_ == 0) {
            throw std::invalid_argument("Buffer pool size must be greater than zero.");
        }
        if (disk_manager_ == nullptr) {
            throw std::invalid_argument("DiskManager pointer cannot be null.");
        }

        page_table_.reserve(pool_size_);
        for(std::size_t i = 0; i < pool_size_; ++i) {
            free_list_.push_back(static_cast<frame_id_t>(i));
        }
      }
bool BufferPoolManager::find_victim_frame(frame_id_t& frame_id) {
    // 1. Prefer an unused frame from free_list_ before evicting anything
    if (!free_list_.empty()) {
        frame_id = free_list_.front();
        free_list_.pop_front();
        return true;
    }

    // 2. Otherwise, ask the LRUReplacer for the oldest unpinned frame
    if (replacer_.victim(frame_id)) {
        Page& victim_page = pages_[frame_id];

        // Write dirty data back to disk before overwriting this frame
        if (victim_page.is_dirty()) {
            disk_manager_->write_page(victim_page.get_page_id(), victim_page.get_data());
            victim_page.set_dirty(false);
        }

        page_table_.erase(victim_page.get_page_id());
        return true;
    }

    // 3. Every single frame in RAM is currently pinned
    return false;
}
Page* BufferPoolManager::fetch_page(page_id_t page_id) {
    if (page_id == INVALID_PAGE_ID) {
        return nullptr;
    }

    // Cache hit: page is already in the buffer pool aka RAM
    const auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {
        const frame_id_t frame_id = it->second;
        Page& page = pages_[frame_id];
        page.increment_pin_count(); // Increment pin count
        replacer_.pin(frame_id); // Mark as pinned in the LRUReplacer
        return &page;
    }

    // Cache Miss: page is not in the buffer pool, need to load it from disk
    frame_id_t frame_id = INVALID_FRAME_ID;
    if(!find_victim_frame(frame_id)){
        return nullptr; // All frames are pinned, cannot evict any page
    }
    Page& page = pages_[frame_id];
    page.reset_memory(); // Clear the page's memory
    page.set_page_id(page_id); // Set the page ID
    page.increment_pin_count(); // Increment pin count
    page.set_dirty(false); // Reset dirty flag

    disk_manager_->read_page(page_id, page.get_data()); // Load page data from disk

    page_table_[page_id] = frame_id; // Update the page table
    replacer_.pin(frame_id); // Mark as pinned in the LRUReplacer
    return &page;
}
bool BufferPoolManager::unpin_page(page_id_t page_id, bool is_dirty) {
    const auto it = page_table_.find(page_id);
    if(it == page_table_.end()){
        return false; // Page not found in the buffer pool
    }

    const frame_id_t frame_id = it->second;
    Page& page = pages_[frame_id];

    if(page.get_pin_count() <= 0){
        return false; // Page is already unpinned
    }

    if(is_dirty){
        page.set_dirty(true); // Mark the page as dirty if modified
    }

    page.set_pin_count(page.get_pin_count() - 1); // Decrement pin count
    if(page.get_pin_count() == 0){
        replacer_.unpin(frame_id); // Mark as unpinned in the LRUReplacer (it makes me slightly uncmofortable that this upin has to be dealt with 2 seperate times once to mark in page object once in the lru object but i cant be bothered to fix it for now)     
    }
    return true;
}

Page* BufferPoolManager::new_page(page_id_t& page_id){
    //check for an available ram fram ebfore we bother to allocate smtg on disk

    frame_id_t frame_id = INVALID_FRAME_ID;
    if(!find_victim_frame(frame_id)){
        return nullptr; // All frames are pinned, cannot evict any page
    }
    const page_id_t allocated_id = disk_manager_->allocate_page(); // Allocate a new page on disk
    if (allocated_id == INVALID_PAGE_ID) {
        // Bitmap is full—return the reserved frame back to free_list_
        free_list_.push_front(frame_id);
        return nullptr;
    }

    page_id = allocated_id; // Output the allocated page ID
    Page& page = pages_[frame_id];
    page.reset_memory(); // Clear the page's memory
    page.set_page_id(page_id); // Set the page ID
    page.set_pin_count(1); // Set pin count to 1 (pinned)
    page.set_dirty(false); // Reset dirty flag

    //persist the initial zeroed 4KB page onto the disk
    disk_manager_ -> write_page(page_id, page.get_data());

    page_table_[page_id] = frame_id; // Update the page table
    replacer_.pin(frame_id); // Mark as pinned in the LRUReplacer
    return &page;
}

bool BufferPoolManager::delete_page(page_id_t page_id) {
    const auto it = page_table_.find(page_id);

    if(it != page_table_.end()){
        const frame_id_t frame_id = it->second;
        Page& page = pages_[frame_id];

        //refuse to delete page bcuz its pinned 
        if(page.get_pin_count() > 0){
            return false;
        }

        replacer_.pin(frame_id); // Mark as pinned in the LRUReplacer to prevent eviction during deletion
        page_table_.erase(page_id); // Remove from page table
        page.reset_memory(); // Clear the page's memory
        page.set_page_id(INVALID_PAGE_ID); // Reset page ID
        page.set_pin_count(0); // Reset pin count
        page.set_dirty(false); // Reset dirty flag

        free_list_.push_back(frame_id); // Return the frame to the free list
    }

    disk_manager_->deallocate_page(page_id); // Deallocate the page on disk
    return true;
}

void BufferPoolManager::flush_all_pages() {
    for (auto& [page_id, frame_id] : page_table_) {
        Page& page = pages_[frame_id];
        if (page.is_dirty()) {
            disk_manager_->write_page(page_id, page.get_data());
            page.set_dirty(false); // Reset dirty flag after flushing
        }
    }
}

PageGuard BufferPoolManager::fetch_page_guard(page_id_t page_id) {
    Page* page = fetch_page(page_id);
    return page != nullptr ? PageGuard(this, page) : PageGuard();
}

PageGuard BufferPoolManager::new_page_guard(page_id_t& page_id) {
    Page* page = new_page(page_id);
    return page != nullptr ? PageGuard(this, page) : PageGuard();
}

}
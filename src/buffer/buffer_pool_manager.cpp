#include "common/types.hpp"
#include "buffer/lru_replacer.hpp"
#include "buffer/buffer_pool_manager.hpp"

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


}
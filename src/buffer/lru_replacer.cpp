#include "buffer/lru_replacer.hpp"

#include <stdexcept>

namespace db {
LRUReplacer::LRUReplacer(std::size_t num_pages) : num_pages_(num_pages){
    lru_map_.reserve(num_pages_);
}

bool LRUReplacer::victim(frame_id_t& frame_id) {
    if (lru_list_.empty()) {
        return false;
    }

    frame_id = lru_list_.back();
    lru_map_.erase(frame_id);
    lru_list_.pop_back(); //cuz back is least recently used, so we remove it from the list
    return true;
}

void LRUReplacer::pin(frame_id_t frame_id) {
    const auto it = lru_map_.find(frame_id);
    if (it == lru_map_.end()) {
        //alr pinned 
        return;
    }
    lru_list_.erase(it->second); //remove from list
    lru_map_.erase(it); //remove from map
}
void LRUReplacer::unpin(frame_id_t frame_id) {
    if (frame_id < 0 || static_cast<std::size_t>(frame_id) >= num_pages_) {
        throw std::out_of_range("Frame ID is out of valid range.");
    }

    const auto it = lru_map_.find(frame_id);
    if (it != lru_map_.end()) {
        return; //already unpinned, do nothing
    }   
    lru_list_.push_front(frame_id); //add to front (most recently used)
    lru_map_[frame_id] = lru_list_.begin(); //map frame_id to its position in the list
}
std::size_t LRUReplacer::size() const {
    return lru_list_.size();
}

}// namespace db
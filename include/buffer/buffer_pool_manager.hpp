#pragma once

#include <cstddef>
#include <list>
#include <memory>
#include <unordered_map>
#include "buffer/page_guard.hpp"
#include "buffer/lru_replacer.hpp"
#include "common/types.hpp"
#include "storage/disk_manager.hpp"
#include "storage/page.hpp"

namespace db {
class BufferPoolManager {
public: 
    BufferPoolManager(std::size_t pool_size,  DiskManager* disk_manager);
    ~BufferPoolManager() = default;

    //prevent copying as always 
    BufferPoolManager(const BufferPoolManager&) = delete;
    BufferPoolManager& operator=(const BufferPoolManager&) = delete;

    //fetches a page from the buffer pool, if not present, loads it from disk and pins it.
    //returns nnullptr if all frames in pool are currently pinned and cannot be evicted
    Page* fetch_page(page_id_t page_id);

    //decrement the pin count of a page and marks it dirty if modified
    //returns false if the page is not in the pool or its pin count is already 0
    bool unpin_page(page_id_t page_id, bool is_dirty);


    //Immediately writes a page 4KB buffer to disk regardless or pin count and stuff and clears its dirty flag
    //return false if the page is not in the pool
    bool flush_page(page_id_t page_id);

    //allocates a brand new page on disk, loads it into a pinned frame in RAM, and outputs its page_id
    Page* new_page(page_id_t& page_id);

    //Deletes a pager from both ram and disk bitmap
    //returns false if page is currently pinned bcuz, well, you can't delete a page in use 🐥
    bool delete_page(page_id_t page_id);

    //Flushes every dirty page currently in the pool to disk
    void flush_all_pages();

    std::size_t get_pool_size() const { return pool_size_; }

        // RAII helpers that return an auto-unpinning PageGuard (invalid guard if pool is saturated)
    PageGuard fetch_page_guard(page_id_t page_id);
    PageGuard new_page_guard(page_id_t& page_id);
private:
    //helper: grabs a frame from free_list_ first or evicts an unpinned frame via replacer_
    bool find_victim_frame(frame_id_t& frame_id);

    std::size_t pool_size_; //total number of pages in the buffer pool

    DiskManager* disk_manager_; //pointer to the disk manager for disk I/O

    //fized array of pool size 4KB frames in RAM, each frame can hold a page
    std::unique_ptr<Page[]> pages_;

    //maps an on disk page_id -> the ram frame_id where it is currently loaded in the buffer pool
    std::unordered_map<page_id_t, frame_id_t> page_table_;

    LRUReplacer replacer_; //LRU replacer for unpinned pages


    std::list<frame_id_t> free_list_; //list of frame_ids that are currently free and available for allocation

        

};

}
#pragma once 
#include <cstddef>
#include <list>
#include <unordered_map>

#include "common/types.hpp"

namespace db{
    class LRUReplacer {
    public:
        explicit LRUReplacer(std::size_t num_pages);
        ~LRUReplacer() = default; //destructor code to default

        //preventing copy and assignment
        LRUReplacer(const LRUReplacer &) = delete;
        LRUReplacer &operator=(const LRUReplacer &) = delete;

        ///selects the least recently used and unpinned from for eviction and removes it bcuz well, LRU
        bool victim(frame_id_t& frame_id);

        //marks a frame as pinned (in use), making sure it is not considered for eviction
        void pin(frame_id_t frame_id);

        //mark frame as unpinned (not in use), making it a candidate for eviction
        void unpin(frame_id_t frame_id);

        //returns the  number of frames currently available for eviction
        std::size_t size() const;
    private:
        std::size_t num_pages_; 

        //doubly linked list storing unpinned frame id
        //front () = Most recently used, back() = least recently used
        std::list<frame_id_t> lru_list_;


        //maps frame_id -> its exact node in the lru_list_ for O(1) access
        std::unordered_map<frame_id_t, std::list<frame_id_t>::iterator> lru_map_;

    };
}//namespace db
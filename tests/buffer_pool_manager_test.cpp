#include <gtest/gtest.h>
#include "buffer/buffer_pool_manager.hpp"
#include "buffer/page_guard.hpp"
#include<cstring>
#include <filesystem>
#include<string>
#include<vector>

#include "common/types.hpp"
#include "storage/disk_manager.hpp"
#include "storage/page.hpp"

namespace db {

class BufferPoolManagerTest : public ::testing::Test {
protected:
    const std::string test_db_file_ = "test_bpm.db";

    void SetUp() override {
        std::filesystem::remove(test_db_file_); // Ensure a clean slate for each test
    }
    void TearDown() override {
        std::filesystem::remove(test_db_file_); // Clean up after each test
    }
};

TEST_F(BufferPoolManagerTest, NewPageAndCacheHit) {
    DiskManager disk_manager(test_db_file_);
    BufferPoolManager bpm(4, &disk_manager);

    page_id_t page_id = INVALID_PAGE_ID;
    Page* page = bpm.new_page(page_id);
    ASSERT_NE(page, nullptr);
    EXPECT_EQ(page_id, 1);
    EXPECT_EQ(page->get_pin_count(), 1);
    
    const std::string payload = "🐥";
    std::memcpy(page->get_data() , payload.c_str(), payload.size());

    //Fetching same page while in alr ram must return same frame pointer
    Page* fetched_page = bpm.fetch_page(page_id);
    EXPECT_EQ(fetched_page, page);
    EXPECT_EQ(fetched_page->get_pin_count(), 2); // Pin count should increment

    //unpin twice to bring pin count back to 0
    EXPECT_TRUE(bpm.unpin_page(page_id, true));
    EXPECT_EQ(fetched_page->get_pin_count(), 1);

    EXPECT_TRUE(bpm.unpin_page(page_id, true));
    EXPECT_EQ(fetched_page->get_pin_count(), 0);

    //unpinning page whos pin is already 0 should return false
    EXPECT_FALSE(bpm.unpin_page(page_id, false));
};

TEST_F(BufferPoolManagerTest, PoolSaturationBlocksNewAllocations) {
    constexpr std::size_t pool_size = 3;
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(pool_size, &dm);

    std::vector<page_id_t> pinned_ids;
    for (std::size_t i = 0; i < pool_size; ++i) {
        page_id_t pid = INVALID_PAGE_ID;
        Page* page = bpm.new_page(pid);
        ASSERT_NE(page, nullptr);
        pinned_ids.push_back(pid);
    }

    // All 3 frames are pinned—no free frames and no evictable victims exist
    page_id_t overflow_id = INVALID_PAGE_ID;
    EXPECT_EQ(bpm.new_page(overflow_id), nullptr);
    EXPECT_EQ(bpm.fetch_page(99), nullptr);

    // Unpin one frame; now a new allocation can evict it and succeed
    EXPECT_TRUE(bpm.unpin_page(pinned_ids[0], false));
    Page* reclaimed = bpm.new_page(overflow_id);
    ASSERT_NE(reclaimed, nullptr);
    EXPECT_EQ(overflow_id, 4);
}

TEST_F(BufferPoolManagerTest, DirtyPageEvictionPersistsToDisk) {
    // Small pool of 2 frames forces evictions on the 3rd and 4th pages
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(2, &dm);

    page_id_t pid_a = INVALID_PAGE_ID;
    page_id_t pid_b = INVALID_PAGE_ID;
    Page* page_a = bpm.new_page(pid_a);
    Page* page_b = bpm.new_page(pid_b);
    ASSERT_NE(page_a, nullptr);
    ASSERT_NE(page_b, nullptr);

    const std::string msg_a = "Dirty page A survives eviction";
    const std::string msg_b = "Dirty page B survives eviction";
    std::memcpy(page_a->get_data(), msg_a.data(), msg_a.size());
    std::memcpy(page_b->get_data(), msg_b.data(), msg_b.size());

    // Unpin A first (becomes LRU), then B (becomes MRU)
    EXPECT_TRUE(bpm.unpin_page(pid_a, true));
    EXPECT_TRUE(bpm.unpin_page(pid_b, true));

    // Allocating C and D evicts A and B, forcing both dirty pages to flush to disk
    page_id_t pid_c = INVALID_PAGE_ID;
    page_id_t pid_d = INVALID_PAGE_ID;
    ASSERT_NE(bpm.new_page(pid_c), nullptr);
    ASSERT_NE(bpm.new_page(pid_d), nullptr);
    EXPECT_TRUE(bpm.unpin_page(pid_c, false));
    EXPECT_TRUE(bpm.unpin_page(pid_d, false));

    // Reload A and B from disk on cache misses and verify contents
    Page* reloaded_a = bpm.fetch_page(pid_a);
    ASSERT_NE(reloaded_a, nullptr);
    EXPECT_EQ(std::memcmp(reloaded_a->get_data(), msg_a.data(), msg_a.size()), 0);
    EXPECT_TRUE(bpm.unpin_page(pid_a, false));

    Page* reloaded_b = bpm.fetch_page(pid_b);
    ASSERT_NE(reloaded_b, nullptr);
    EXPECT_EQ(std::memcmp(reloaded_b->get_data(), msg_b.data(), msg_b.size()), 0);
    EXPECT_TRUE(bpm.unpin_page(pid_b, false));
}

TEST_F(BufferPoolManagerTest, StickyDirtyFlagAcrossMultiplePins) {
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(1, &dm);

    page_id_t pid = INVALID_PAGE_ID;
    Page* page = bpm.new_page(pid);
    ASSERT_NE(page, nullptr);

    // Pin a second time (pin_count == 2)
    ASSERT_EQ(bpm.fetch_page(pid), page);

    const std::string secret = "Must not lose dirty status";
    std::memcpy(page->get_data(), secret.data(), secret.size());

    // First unpin marks dirty=true; second unpin passes dirty=false
    EXPECT_TRUE(bpm.unpin_page(pid, true));
    EXPECT_TRUE(bpm.unpin_page(pid, false));
    EXPECT_TRUE(page->is_dirty());

    // Force eviction of the single frame, then reload from disk
    page_id_t other_id = INVALID_PAGE_ID;
    ASSERT_NE(bpm.new_page(other_id), nullptr);
    EXPECT_TRUE(bpm.unpin_page(other_id, false));

    Page* reloaded = bpm.fetch_page(pid);
    ASSERT_NE(reloaded, nullptr);
    EXPECT_EQ(std::memcmp(reloaded->get_data(), secret.data(), secret.size()), 0);
}

TEST_F(BufferPoolManagerTest, DeletePageFreesFrameAndDiskSlot) {
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(2, &dm);

    page_id_t pid = INVALID_PAGE_ID;
    Page* page = bpm.new_page(pid);
    ASSERT_NE(page, nullptr);
    EXPECT_EQ(pid, 1);

    // Cannot delete a page while it is still pinned
    EXPECT_FALSE(bpm.delete_page(pid));

    // Unpin and delete: frees both the RAM frame and the BitmapPage slot
    EXPECT_TRUE(bpm.unpin_page(pid, false));
    EXPECT_TRUE(bpm.delete_page(pid));

    // Next allocation should reuse page_id 1 from the bitmap
    page_id_t reused_id = INVALID_PAGE_ID;
    Page* reused_page = bpm.new_page(reused_id);
    ASSERT_NE(reused_page, nullptr);
    EXPECT_EQ(reused_id, 1);
}

TEST_F(BufferPoolManagerTest, FlushAllPagesPersistsAcrossRestart) {
    const std::string msg1 = "Flushed page one";
    const std::string msg2 = "Flushed page two";
    page_id_t pid1 = INVALID_PAGE_ID;
    page_id_t pid2 = INVALID_PAGE_ID;

    {
        DiskManager dm(test_db_file_);
        BufferPoolManager bpm(4, &dm);

        Page* p1 = bpm.new_page(pid1);
        Page* p2 = bpm.new_page(pid2);
        ASSERT_NE(p1, nullptr);
        ASSERT_NE(p2, nullptr);

        std::memcpy(p1->get_data(), msg1.data(), msg1.size());
        std::memcpy(p2->get_data(), msg2.data(), msg2.size());

        // Mark p1 dirty via unpin; leave p2 still pinned but dirty
        EXPECT_TRUE(bpm.unpin_page(pid1, true));
        p2->set_dirty(true);

        bpm.flush_all_pages();
        EXPECT_FALSE(p1->is_dirty());
        EXPECT_FALSE(p2->is_dirty());
    }

    // Reopen database from scratch and verify both pages survived on disk
    {
        DiskManager dm(test_db_file_);
        BufferPoolManager bpm(4, &dm);

        Page* p1 = bpm.fetch_page(pid1);
        Page* p2 = bpm.fetch_page(pid2);
        ASSERT_NE(p1, nullptr);
        ASSERT_NE(p2, nullptr);

        EXPECT_EQ(std::memcmp(p1->get_data(), msg1.data(), msg1.size()), 0);
        EXPECT_EQ(std::memcmp(p2->get_data(), msg2.data(), msg2.size()), 0);
    }
}
// RAII helpers that return an auto-unpinning PageGuard (invalid guard if pool is saturated)
PageGuard fetch_page_guard(page_id_t page_id);
PageGuard new_page_guard(page_id_t& page_id);
}  // namespace db
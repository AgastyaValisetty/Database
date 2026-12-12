#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>

#include "buffer/buffer_pool_manager.hpp"
#include "buffer/page_guard.hpp"
#include "common/types.hpp"
#include "storage/disk_manager.hpp"

namespace db {

class PageGuardTest : public ::testing::Test {
protected:
    const std::string test_db_file_ = "test_page_guard.db";

    void SetUp() override {
        std::filesystem::remove(test_db_file_);
    }

    void TearDown() override {
        std::filesystem::remove(test_db_file_);
    }
};

TEST_F(PageGuardTest, AutoUnpinOnScopeExit) {
    // 1-frame pool makes pin leaks immediately visible
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(1, &dm);

    page_id_t pid1 = INVALID_PAGE_ID;
    {
        PageGuard guard = bpm.new_page_guard(pid1);
        ASSERT_TRUE(guard.is_valid());
        EXPECT_EQ(guard.get_page_id(), 1);
        EXPECT_FALSE(guard.is_dirty());

        // While guard is in scope, the single frame is pinned—another allocation must fail
        page_id_t blocked_id = INVALID_PAGE_ID;
        PageGuard blocked = bpm.new_page_guard(blocked_id);
        EXPECT_FALSE(blocked.is_valid());
        EXPECT_FALSE(static_cast<bool>(blocked));
        EXPECT_EQ(blocked.get_page_id(), INVALID_PAGE_ID);
    }  // ~PageGuard() runs here and auto-unpins pid1

    // Frame is now unpinned and evictable, so allocating page 2 succeeds
    page_id_t pid2 = INVALID_PAGE_ID;
    PageGuard guard2 = bpm.new_page_guard(pid2);
    ASSERT_TRUE(guard2.is_valid());
    EXPECT_EQ(guard2.get_page_id(), 2);
}

TEST_F(PageGuardTest, DirtyTrackingAndEvictionPersistence) {
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(1, &dm);

    const std::string message = "Persisted automatically via PageGuard";
    page_id_t pid1 = INVALID_PAGE_ID;

    {
        PageGuard guard = bpm.new_page_guard(pid1);
        ASSERT_TRUE(guard);
        EXPECT_FALSE(guard.is_dirty());

        // Calling get_data_mut() automatically flips is_dirty_ to true
        char* buf = guard.get_data_mut();
        EXPECT_TRUE(guard.is_dirty());
        std::memcpy(buf, message.data(), message.size());
    }  // Auto-unpins with is_dirty = true

    // Allocate page 2 in the 1-frame pool to force eviction and disk flush of pid1
    page_id_t pid2 = INVALID_PAGE_ID;
    {
        PageGuard guard2 = bpm.new_page_guard(pid2);
        ASSERT_TRUE(guard2);
    }

    // Fetch pid1 back using read-only get_data() and verify contents + clean state
    PageGuard read_guard = bpm.fetch_page_guard(pid1);
    ASSERT_TRUE(read_guard);
    EXPECT_FALSE(read_guard.is_dirty());
    EXPECT_EQ(std::memcmp(read_guard.get_data(), message.data(), message.size()), 0);
}

TEST_F(PageGuardTest, TypedOverlayHelpers) {
    struct MockHeader {
        uint32_t magic;
        uint32_t slot_count;
    };

    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(1, &dm);

    page_id_t pid = INVALID_PAGE_ID;
    {
        PageGuard guard = bpm.new_page_guard(pid);
        ASSERT_TRUE(guard);

        auto* header = guard.as_mut<MockHeader>();
        EXPECT_TRUE(guard.is_dirty());
        header->magic = 0xDEADBEEFu;
        header->slot_count = 42u;
    }

    // Force eviction, then reload and inspect via const as<T>()
    page_id_t evict_pid = INVALID_PAGE_ID;
    {
        PageGuard evict_guard = bpm.new_page_guard(evict_pid);
        ASSERT_TRUE(evict_guard);
    }

    PageGuard verify_guard = bpm.fetch_page_guard(pid);
    ASSERT_TRUE(verify_guard);
    const auto* header = verify_guard.as<MockHeader>();
    EXPECT_FALSE(verify_guard.is_dirty());
    EXPECT_EQ(header->magic, 0xDEADBEEFu);
    EXPECT_EQ(header->slot_count, 42u);
}

TEST_F(PageGuardTest, ManualDropReleasesPinEarly) {
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(1, &dm);

    page_id_t pid1 = INVALID_PAGE_ID;
    PageGuard guard1 = bpm.new_page_guard(pid1);
    ASSERT_TRUE(guard1);

    // Manually release pin before guard1 leaves scope
    guard1.drop();
    EXPECT_FALSE(guard1.is_valid());
    EXPECT_EQ(guard1.get_page_id(), INVALID_PAGE_ID);

    // Calling drop() again must be a safe no-op (no double-unpin)
    guard1.drop();

    // Since guard1 dropped its pin early, guard2 can claim the single frame immediately
    page_id_t pid2 = INVALID_PAGE_ID;
    PageGuard guard2 = bpm.new_page_guard(pid2);
    ASSERT_TRUE(guard2);
    EXPECT_EQ(guard2.get_page_id(), 2);
}

TEST_F(PageGuardTest, MoveSemanticsTransferOwnership) {
    DiskManager dm(test_db_file_);
    BufferPoolManager bpm(2, &dm);

    page_id_t pid1 = INVALID_PAGE_ID;
    PageGuard g1 = bpm.new_page_guard(pid1);
    ASSERT_TRUE(g1);

    // Move constructor transfers ownership and invalidates g1
    PageGuard g2 = std::move(g1);
    EXPECT_FALSE(g1.is_valid());
    EXPECT_TRUE(g2.is_valid());
    EXPECT_EQ(g2.get_page_id(), pid1);

    // Pin the second frame so the 2-frame pool is completely saturated
    page_id_t pid2 = INVALID_PAGE_ID;
    PageGuard g3 = bpm.new_page_guard(pid2);
    ASSERT_TRUE(g3);

    page_id_t pid3 = INVALID_PAGE_ID;
    EXPECT_FALSE(bpm.new_page_guard(pid3).is_valid());

    // Move-assigning g2 into g3 must drop pid2's pin before taking over pid1
    g3 = std::move(g2);
    EXPECT_FALSE(g2.is_valid());
    EXPECT_TRUE(g3.is_valid());
    EXPECT_EQ(g3.get_page_id(), pid1);

    // pid2 was released by the move assignment, so allocating pid3 now succeeds
    PageGuard g4 = bpm.new_page_guard(pid3);
    ASSERT_TRUE(g4);
    EXPECT_EQ(g4.get_page_id(), 3);
}

}  // namespace db
#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

#include "storage/bitmap_page.hpp"
#include "storage/page.hpp"

namespace db {

TEST(BitmapPageTest, InitialStateAllFree) {
    BitmapPage bitmap;

    EXPECT_EQ(bitmap.get_allocated_count(), 0u);
    EXPECT_TRUE(bitmap.is_page_free(0));
    EXPECT_TRUE(bitmap.is_page_free(BitmapPage::MAX_PAGES - 1));

    // Out-of-bounds offsets must return false
    EXPECT_FALSE(bitmap.is_page_free(BitmapPage::MAX_PAGES));
}

TEST(BitmapPageTest, AllocateAndDeallocateBasic) {
    BitmapPage bitmap;
    uint32_t offset = 0;

    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 0u);
    EXPECT_FALSE(bitmap.is_page_free(0));
    EXPECT_EQ(bitmap.get_allocated_count(), 1u);

    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 1u);
    EXPECT_FALSE(bitmap.is_page_free(1));
    EXPECT_EQ(bitmap.get_allocated_count(), 2u);

    EXPECT_TRUE(bitmap.deallocate_page(0));
    EXPECT_TRUE(bitmap.is_page_free(0));
    EXPECT_FALSE(bitmap.is_page_free(1));
    EXPECT_EQ(bitmap.get_allocated_count(), 1u);
}

TEST(BitmapPageTest, ReusesLowestFreedOffset) {
    BitmapPage bitmap;
    uint32_t offset = 0;

    // Allocate 0, 1, 2, 3, 4
    for (uint32_t expected = 0; expected < 5; ++expected) {
        ASSERT_TRUE(bitmap.allocate_page(offset));
        EXPECT_EQ(offset, expected);
    }

    // Free 3 first, then 1
    EXPECT_TRUE(bitmap.deallocate_page(3));
    EXPECT_TRUE(bitmap.deallocate_page(1));
    EXPECT_EQ(bitmap.get_allocated_count(), 3u);

    // Should reclaim lowest freed offset (1), then (3), before moving to (5)
    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 1u);

    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 3u);

    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 5u);
}

TEST(BitmapPageTest, DoubleFreeAndOutOfBoundsReturnFalse) {
    BitmapPage bitmap;
    uint32_t offset = 0;

    // Deallocating an already-free page fails
    EXPECT_FALSE(bitmap.deallocate_page(0));

    ASSERT_TRUE(bitmap.allocate_page(offset));
    EXPECT_TRUE(bitmap.deallocate_page(offset));

    // Double-free fails and doesn't underflow allocated count
    EXPECT_FALSE(bitmap.deallocate_page(offset));
    EXPECT_EQ(bitmap.get_allocated_count(), 0u);

    // Out-of-bounds deallocation fails
    EXPECT_FALSE(bitmap.deallocate_page(BitmapPage::MAX_PAGES));
}

TEST(BitmapPageTest, FillToCapacityAndReclaim) {
    BitmapPage bitmap;
    uint32_t offset = 0;

    for (uint32_t i = 0; i < BitmapPage::MAX_PAGES; ++i) {
        ASSERT_TRUE(bitmap.allocate_page(offset));
        EXPECT_EQ(offset, i);
    }

    EXPECT_EQ(bitmap.get_allocated_count(), BitmapPage::MAX_PAGES);

    // Bitmap is completely full
    EXPECT_FALSE(bitmap.allocate_page(offset));

    // Free one page in the middle and verify wrap-around allocation finds it
    EXPECT_TRUE(bitmap.deallocate_page(15000));
    EXPECT_TRUE(bitmap.allocate_page(offset));
    EXPECT_EQ(offset, 15000u);
    EXPECT_FALSE(bitmap.allocate_page(offset));
}

TEST(BitmapPageTest, OverlayInsideRawPageBuffer) {
    Page disk_page;
    auto* bitmap = reinterpret_cast<BitmapPage*>(disk_page.get_data());

    uint32_t offset = 0;
    ASSERT_TRUE(bitmap->allocate_page(offset));
    ASSERT_TRUE(bitmap->allocate_page(offset));
    ASSERT_TRUE(bitmap->deallocate_page(0));

    // Simulate flushing those 4096 bytes to disk and reading them into a fresh Page
    Page reloaded_page;
    std::memcpy(reloaded_page.get_data(), disk_page.get_data(), PAGE_SIZE);

    const auto* reloaded_bitmap = reinterpret_cast<const BitmapPage*>(reloaded_page.get_data());
    EXPECT_EQ(reloaded_bitmap->get_allocated_count(), 1u);
    EXPECT_TRUE(reloaded_bitmap->is_page_free(0));
    EXPECT_FALSE(reloaded_bitmap->is_page_free(1));
}

}  // namespace db
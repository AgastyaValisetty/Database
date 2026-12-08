#include <gtest/gtest.h>
#include "buffer/lru_replacer.hpp"

#include <stdexcept>
#include <common/types.hpp>


namespace db {
TEST(LRUReplacerTest, EmptyReplacer) {
    LRUReplacer replacer(5);
    frame_id_t frame_id = INVALID_FRAME_ID;

    EXPECT_EQ(replacer.size(), 0u);
    EXPECT_FALSE(replacer.victim(frame_id));
}

TEST(LRUReplacerTest, UnpinAndVictimOrder) {
    LRUReplacer replacer(5);
    
    replacer.unpin(1);
    replacer.unpin(2);
    replacer.unpin(3);
    replacer.unpin(4);
    
    EXPECT_EQ(replacer.size(), 4u);

    frame_id_t victim = INVALID_FRAME_ID;

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 1);

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 2);

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 3);

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 4);

    EXPECT_EQ(replacer.size(), 0u);   
    EXPECT_FALSE(replacer.victim(victim));
}

TEST(LRUReplacerTest, PinRemovesCandidateFromEviction) {
    LRUReplacer replacer(4);

    replacer.unpin(0);
    replacer.unpin(1);
    replacer.unpin(2);
    EXPECT_EQ(replacer.size(), 3u);

    // Pin frame 1 (it is now actively in use and cannot be evicted)
    replacer.pin(1);
    EXPECT_EQ(replacer.size(), 2u);

    frame_id_t victim = INVALID_FRAME_ID;
    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 0);

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 2);
    EXPECT_EQ(replacer.size(), 0u);

    // Once frame 1 finishes being used and is unpinned again, it becomes evictable
    replacer.unpin(1);
    EXPECT_EQ(replacer.size(), 1u);
    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 1);
}

TEST(LRUReplacerTest, DuplicatePinAndUnpinAreIdempotent) {
    LRUReplacer replacer(4);

    replacer.unpin(0);
    replacer.unpin(1);
    replacer.unpin(0);  // Duplicate unpin should not duplicate entry or change order
    EXPECT_EQ(replacer.size(), 2u);

    frame_id_t victim = INVALID_FRAME_ID;
    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 0);

    // Pinning a frame that isn't in the replacer is a safe no-op
    replacer.pin(0);
    replacer.pin(3);
    EXPECT_EQ(replacer.size(), 1u);

    EXPECT_TRUE(replacer.victim(victim));
    EXPECT_EQ(victim, 1);
}

TEST(LRUReplacerTest, OutOfRangeUnpinThrows) {
    LRUReplacer replacer(4);

    EXPECT_THROW(replacer.unpin(INVALID_FRAME_ID), std::out_of_range);
    EXPECT_THROW(replacer.unpin(4), std::out_of_range);
}

}  // namespace db
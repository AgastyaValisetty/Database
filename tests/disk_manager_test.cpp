#include <gtest/gtest.h>

#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>

#include "common/types.hpp"
#include "storage/disk_manager.hpp"
#include "storage/page.hpp"

namespace db {

class DiskManagerTest : public ::testing::Test {
protected:
    const std::string test_db_file_ = "test_disk_manager.db";

    void SetUp() override {
        std::filesystem::remove(test_db_file_);
    }

    void TearDown() override {
        std::filesystem::remove(test_db_file_);
    }
};

TEST_F(DiskManagerTest, WriteAndReadSinglePage) {
    DiskManager dm(test_db_file_);

    // Page 0 is already written on initialization for the BitmapPage
    EXPECT_EQ(dm.get_file_size(), PAGE_SIZE);
    EXPECT_EQ(dm.get_allocated_page_count(), 0u);

    Page write_page;
    const std::string message = "Hello, database storage engine!";
    std::memcpy(write_page.get_data(), message.data(), message.size());

    page_id_t pid = dm.allocate_page();
    EXPECT_EQ(pid, 1);
    EXPECT_EQ(dm.get_allocated_page_count(), 1u);

    dm.write_page(pid, write_page.get_data());
    EXPECT_EQ(dm.get_file_size(), 2 * PAGE_SIZE);

    Page read_page;
    dm.read_page(pid, read_page.get_data());
    EXPECT_EQ(std::memcmp(write_page.get_data(), read_page.get_data(), PAGE_SIZE), 0);
}

TEST_F(DiskManagerTest, PersistenceAndFreeSpaceAcrossReopen) {
    const std::string msg1 = "Page one survives restart";
    const std::string msg2 = "Page two survives restart";

    // Scope 1: allocate pages 1, 2, 3; write 1 & 2; deallocate page 2
    {
        DiskManager dm(test_db_file_);
        Page p1;
        Page p2;
        std::memcpy(p1.get_data(), msg1.data(), msg1.size());
        std::memcpy(p2.get_data(), msg2.data(), msg2.size());

        EXPECT_EQ(dm.allocate_page(), 1);
        EXPECT_EQ(dm.allocate_page(), 2);
        EXPECT_EQ(dm.allocate_page(), 3);

        dm.write_page(1, p1.get_data());
        dm.write_page(2, p2.get_data());

        // Free page 2 before closing
        dm.deallocate_page(2);
        EXPECT_EQ(dm.get_allocated_page_count(), 2u);
    }

    // Scope 2: reopen and verify persisted data + bitmap state
    {
        DiskManager dm(test_db_file_);
        EXPECT_EQ(dm.get_allocated_page_count(), 2u);

        // Next allocation must reclaim freed page 2, then move to page 4
        EXPECT_EQ(dm.allocate_page(), 2);
        EXPECT_EQ(dm.allocate_page(), 4);

        Page read1;
        dm.read_page(1, read1.get_data());
        EXPECT_EQ(std::memcmp(read1.get_data(), msg1.data(), msg1.size()), 0);
    }
}

TEST_F(DiskManagerTest, RandomOffsetAccessAndOverwrite) {
    DiskManager dm(test_db_file_);

    Page page_a;
    Page page_b;
    std::memset(page_a.get_data(), 'A', PAGE_SIZE);
    std::memset(page_b.get_data(), 'B', PAGE_SIZE);

    dm.write_page(5, page_a.get_data());
    dm.write_page(2, page_b.get_data());

    Page read_buf;
    dm.read_page(5, read_buf.get_data());
    EXPECT_EQ(std::memcmp(read_buf.get_data(), page_a.get_data(), PAGE_SIZE), 0);

    dm.read_page(2, read_buf.get_data());
    EXPECT_EQ(std::memcmp(read_buf.get_data(), page_b.get_data(), PAGE_SIZE), 0);

    dm.write_page(5, page_b.get_data());
    dm.read_page(5, read_buf.get_data());
    EXPECT_EQ(std::memcmp(read_buf.get_data(), page_b.get_data(), PAGE_SIZE), 0);
}

TEST_F(DiskManagerTest, ReadPastEndOfFileReturnsZeros) {
    DiskManager dm(test_db_file_);

    Page read_buf;
    std::memset(read_buf.get_data(), 0xFF, PAGE_SIZE);

    dm.read_page(10, read_buf.get_data());

    Page zero_page;
    EXPECT_EQ(std::memcmp(read_buf.get_data(), zero_page.get_data(), PAGE_SIZE), 0);
}

TEST_F(DiskManagerTest, InvalidOperationsThrow) {
    DiskManager dm(test_db_file_);
    Page p;

    EXPECT_THROW(dm.read_page(INVALID_PAGE_ID, p.get_data()), std::invalid_argument);
    EXPECT_THROW(dm.write_page(INVALID_PAGE_ID, p.get_data()), std::invalid_argument);

    // Cannot deallocate reserved bitmap page 0, unallocated pages, or double-free
    EXPECT_THROW(dm.deallocate_page(DiskManager::BITMAP_PAGE_ID), std::invalid_argument);
    EXPECT_THROW(dm.deallocate_page(1), std::invalid_argument);

    page_id_t pid = dm.allocate_page();
    dm.deallocate_page(pid);
    EXPECT_THROW(dm.deallocate_page(pid), std::invalid_argument);
}

}  // namespace db
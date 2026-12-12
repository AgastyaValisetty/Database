cmake_minimum_required(VERSION 3.20)
project(Database LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(database_lib
    src/storage/disk_manager.cpp
    src/storage/bitmap_page.cpp
    src/buffer/lru_replacer.cpp
    src/buffer/buffer_pool_manager.cpp
    src/buffer/page_guard.cpp
)
target_include_directories(database_lib PUBLIC include)

include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
include(GoogleTest)

add_executable(disk_manager_test tests/disk_manager_test.cpp)
target_link_libraries(disk_manager_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(disk_manager_test)

add_executable(bitmap_page_test tests/bitmap_page_test.cpp)
target_link_libraries(bitmap_page_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(bitmap_page_test)

add_executable(lru_replacer_test tests/lru_replacer_test.cpp)
target_link_libraries(lru_replacer_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(lru_replacer_test)

add_executable(buffer_pool_manager_test tests/buffer_pool_manager_test.cpp)
target_link_libraries(buffer_pool_manager_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(buffer_pool_manager_test)

add_executable(page_guard_test tests/page_guard_test.cpp)
target_link_libraries(page_guard_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(page_guard_test)
cmake_minimum_required(VERSION 3.20)
project(Database LANGUAGES CXX)

# Enforce C++20
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for VS Code / clangd IntelliSense
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 1. Core database library
# Add each new .cpp file here as you create it
add_library(database_lib
    src/storage/disk_manager.cpp
    src/storage/bitmap_page.cpp
    # src/buffer/buffer_pool_manager.cpp
)

# Expose include/ so any file can write #include "storage/disk_manager.hpp"
target_include_directories(database_lib PUBLIC
    ${PROJECT_SOURCE_DIR}/include
)

# Strict compiler warnings
if(MSVC)
    target_compile_options(database_lib PRIVATE /W4)
else()
    target_compile_options(database_lib PRIVATE -Wall -Wextra -Wpedantic)
endif()

# 2. GoogleTest via FetchContent
include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# 3. Unit tests
enable_testing()
include(GoogleTest)

add_executable(disk_manager_test tests/disk_manager_test.cpp)
target_link_libraries(disk_manager_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(disk_manager_test)

# Uncomment once you create bitmap_page_test.cpp:
add_executable(bitmap_page_test tests/bitmap_page_test.cpp)
target_link_libraries(bitmap_page_test PRIVATE database_lib GTest::gtest_main)
gtest_discover_tests(bitmap_page_test)
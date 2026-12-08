#include <gtest/gtest.h>
#include "buffer/buffer_pool_manager.hpp"

#include<cstring>
#include <filesystem>
#include<string>
#include<vector>

#include "common/types.hpp"
#include "storage/disk_manager.hpp"
#include "storage/page.hpp"

namespace
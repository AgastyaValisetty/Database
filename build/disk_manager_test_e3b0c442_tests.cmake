add_test([=[DiskManagerTest.WriteAndReadSinglePage]=]  D:/Work/DB_Scratch/Database/build/disk_manager_test.exe [==[--gtest_filter=DiskManagerTest.WriteAndReadSinglePage]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiskManagerTest.WriteAndReadSinglePage]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/disk_manager_test.cpp:27]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiskManagerTest.PersistenceAndFreeSpaceAcrossReopen]=]  D:/Work/DB_Scratch/Database/build/disk_manager_test.exe [==[--gtest_filter=DiskManagerTest.PersistenceAndFreeSpaceAcrossReopen]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiskManagerTest.PersistenceAndFreeSpaceAcrossReopen]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/disk_manager_test.cpp:50]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiskManagerTest.RandomOffsetAccessAndOverwrite]=]  D:/Work/DB_Scratch/Database/build/disk_manager_test.exe [==[--gtest_filter=DiskManagerTest.RandomOffsetAccessAndOverwrite]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiskManagerTest.RandomOffsetAccessAndOverwrite]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/disk_manager_test.cpp:89]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiskManagerTest.ReadPastEndOfFileReturnsZeros]=]  D:/Work/DB_Scratch/Database/build/disk_manager_test.exe [==[--gtest_filter=DiskManagerTest.ReadPastEndOfFileReturnsZeros]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiskManagerTest.ReadPastEndOfFileReturnsZeros]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/disk_manager_test.cpp:112]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[DiskManagerTest.InvalidOperationsThrow]=]  D:/Work/DB_Scratch/Database/build/disk_manager_test.exe [==[--gtest_filter=DiskManagerTest.InvalidOperationsThrow]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[DiskManagerTest.InvalidOperationsThrow]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/disk_manager_test.cpp:124]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
set(disk_manager_test_TESTS [==[DiskManagerTest.WriteAndReadSinglePage]==] [==[DiskManagerTest.PersistenceAndFreeSpaceAcrossReopen]==] [==[DiskManagerTest.RandomOffsetAccessAndOverwrite]==] [==[DiskManagerTest.ReadPastEndOfFileReturnsZeros]==] [==[DiskManagerTest.InvalidOperationsThrow]==])

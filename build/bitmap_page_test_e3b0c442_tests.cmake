add_test([=[BitmapPageTest.InitialStateAllFree]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.InitialStateAllFree]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.InitialStateAllFree]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:11]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[BitmapPageTest.AllocateAndDeallocateBasic]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.AllocateAndDeallocateBasic]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.AllocateAndDeallocateBasic]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:22]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[BitmapPageTest.ReusesLowestFreedOffset]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.ReusesLowestFreedOffset]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.ReusesLowestFreedOffset]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:42]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[BitmapPageTest.DoubleFreeAndOutOfBoundsReturnFalse]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.DoubleFreeAndOutOfBoundsReturnFalse]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.DoubleFreeAndOutOfBoundsReturnFalse]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:68]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[BitmapPageTest.FillToCapacityAndReclaim]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.FillToCapacityAndReclaim]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.FillToCapacityAndReclaim]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:86]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
add_test([=[BitmapPageTest.OverlayInsideRawPageBuffer]=]  D:/Work/DB_Scratch/Database/build/bitmap_page_test.exe [==[--gtest_filter=BitmapPageTest.OverlayInsideRawPageBuffer]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BitmapPageTest.OverlayInsideRawPageBuffer]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[D:/Work/DB_Scratch/Database/tests/bitmap_page_test.cpp:107]==]
    WORKING_DIRECTORY [==[D:/Work/DB_Scratch/Database/build]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
set(bitmap_page_test_TESTS [==[BitmapPageTest.InitialStateAllFree]==] [==[BitmapPageTest.AllocateAndDeallocateBasic]==] [==[BitmapPageTest.ReusesLowestFreedOffset]==] [==[BitmapPageTest.DoubleFreeAndOutOfBoundsReturnFalse]==] [==[BitmapPageTest.FillToCapacityAndReclaim]==] [==[BitmapPageTest.OverlayInsideRawPageBuffer]==])

add_library(quick_sort INTERFACE)
target_include_directories(quick_sort INTERFACE include)
target_compile_features(quick_sort INTERFACE cxx_std_20)

add_executable(lab03 src/main.cpp)
target_link_libraries(lab03 PRIVATE quick_sort)

add_executable(lab03_benchmark benchmarks/sort_benchmark.cpp)
target_link_libraries(lab03_benchmark PRIVATE quick_sort)
target_compile_definitions(lab03_benchmark PRIVATE LAB03_BUILD_TYPE="$<CONFIG>")

if(BUILD_TESTING)
    # A package imported in lab02's directory may not be visible here.
    if(NOT TARGET GTest::gtest_main)
        find_package(GTest CONFIG REQUIRED)
    endif()
    add_executable(lab03_tests tests/sort_tests.cpp)
    target_link_libraries(lab03_tests PRIVATE quick_sort GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(lab03_tests TEST_PREFIX quick_sort.)
endif()

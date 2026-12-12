add_library(dynamic_array INTERFACE)
target_include_directories(dynamic_array INTERFACE include)
target_compile_features(dynamic_array INTERFACE cxx_std_20)

add_executable(lab02 src/main.cpp)
target_link_libraries(lab02 PRIVATE dynamic_array)

if(BUILD_TESTING)
    find_package(GTest CONFIG QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.17.0
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(lab02_tests tests/array_tests.cpp)
    target_link_libraries(lab02_tests PRIVATE dynamic_array GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(lab02_tests TEST_PREFIX dynamic_array.)
endif()

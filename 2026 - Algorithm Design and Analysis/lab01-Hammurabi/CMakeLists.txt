add_library(hammurabi_core
    src/round.cpp
    src/save_system.cpp
)
target_compile_features(hammurabi_core PUBLIC cxx_std_20)
target_include_directories(hammurabi_core PUBLIC include)

add_executable(lab01
    src/main.cpp
    src/game.cpp
    src/console_ui.cpp
)
target_link_libraries(lab01 PRIVATE hammurabi_core)

if(BUILD_TESTING)
    add_executable(lab01_tests
        tests/hammurabi_tests.cpp
        src/game.cpp
        src/console_ui.cpp
    )
    target_link_libraries(lab01_tests PRIVATE hammurabi_core)

    foreach(suite validation rounds ratings random saves game)
        add_test(NAME hammurabi_${suite} COMMAND lab01_tests ${suite})
    endforeach()
endif()

cmake_minimum_required(VERSION 3.20)
project(EinsteinChess VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(EINSTEIN_BUILD_TRAINING "Build arena and tuning tools" OFF)
option(EINSTEIN_BUILD_BOTZONE "Build the Botzone adapter" OFF)

add_library(einstein_options INTERFACE)
target_compile_features(einstein_options INTERFACE cxx_std_17)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(einstein_options INTERFACE
        -Wall -Wextra -Wpedantic
    )
endif()

add_library(einstein_core src/core/rules.cpp)
target_include_directories(einstein_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_link_libraries(einstein_core PUBLIC einstein_options)

add_library(einstein_ai
    src/ai/ai.cpp
    src/ai/evaluation.cpp
)
target_link_libraries(einstein_ai PUBLIC einstein_core)

add_library(einstein_app
    src/app/game_controller.cpp
    src/app/dice.cpp
    src/io/storage.cpp
)
target_link_libraries(einstein_app PUBLIC einstein_core einstein_ai)

add_executable(einstein_cli
    apps/cli_main.cpp
    src/ui/console_ui.cpp
)
target_link_libraries(einstein_cli PRIVATE einstein_app)

add_executable(env_check tests/env_check.cpp)
target_link_libraries(env_check PRIVATE einstein_options)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME env_check COMMAND env_check)
    set_tests_properties(env_check PROPERTIES PASS_REGULAR_EXPRESSION "C[+][+]17 ready: 6")
    foreach(test_name IN ITEMS rules controller storage ai)
        add_executable(${test_name}_tests tests/${test_name}_tests.cpp)
        target_link_libraries(${test_name}_tests PRIVATE einstein_app)
        add_test(NAME ${test_name} COMMAND ${test_name}_tests)
    endforeach()
    add_executable(move_tests tests/move_tests.cpp src/ui/console_ui.cpp)
    target_link_libraries(move_tests PRIVATE einstein_app)
    add_test(NAME moves COMMAND move_tests)
endif()

if(EINSTEIN_BUILD_TRAINING)
    add_library(einstein_sim src/training/simulation.cpp)
    target_link_libraries(einstein_sim PUBLIC einstein_ai)

    add_executable(einstein_arena apps/arena_main.cpp)
    target_link_libraries(einstein_arena PRIVATE einstein_sim)

    add_executable(einstein_tune apps/tune_main.cpp)
    target_link_libraries(einstein_tune PRIVATE einstein_sim)

    if(BUILD_TESTING)
        add_executable(simulation_tests tests/simulation_tests.cpp)
        target_link_libraries(simulation_tests PRIVATE einstein_sim)
        add_test(NAME simulation COMMAND simulation_tests "${CMAKE_CURRENT_SOURCE_DIR}/configs/experiments")
    endif()
endif()

if(EINSTEIN_BUILD_BOTZONE)
    find_package(jsoncpp CONFIG REQUIRED)
    add_library(einstein_botzone_protocol STATIC adapters/botzone/protocol.cpp)
    target_include_directories(einstein_botzone_protocol PUBLIC adapters/botzone)
    target_link_libraries(einstein_botzone_protocol PUBLIC einstein_ai JsonCpp::JsonCpp)

    add_executable(einstein_botzone adapters/botzone/main.cpp)
    target_link_libraries(einstein_botzone PRIVATE einstein_botzone_protocol)

    # The course judge uses <jsoncpp/json.h>; JsonCpp exports <json/json.h>.
    set(judger_include_dir "${CMAKE_CURRENT_BINARY_DIR}/judger-compat")
    file(GENERATE OUTPUT "${judger_include_dir}/jsoncpp/json.h" CONTENT "#include <json/json.h>\n")
    add_executable(judger EXCLUDE_FROM_ALL judger.cpp)
    target_include_directories(judger PRIVATE "${judger_include_dir}")
    target_link_libraries(judger PRIVATE JsonCpp::JsonCpp einstein_options)

    if(BUILD_TESTING)
        add_executable(botzone_tests tests/botzone_tests.cpp)
        target_link_libraries(botzone_tests PRIVATE einstein_botzone_protocol)
        add_test(NAME botzone COMMAND botzone_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

        find_package(Python3 3.7 COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_dependencies(botzone_tests judger einstein_botzone)
            add_test(NAME botzone_judger COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/judger_match.py"
                --build-dir "$<TARGET_FILE_DIR:judger>" --check)
        endif()
    endif()
endif()

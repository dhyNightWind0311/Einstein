cmake_minimum_required(VERSION 3.20)
project(EinsteinChess LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(env_check tests/env_check.cpp)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(env_check PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME env_check COMMAND env_check)
    set_tests_properties(env_check PROPERTIES PASS_REGULAR_EXPRESSION "C[+][+]17 ready: 6")
endif()

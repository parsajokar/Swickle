cmake_minimum_required(VERSION 3.16)

project(Swickle LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SWICKLE_BUILD_SWICLI "Build the Swicli REPL executable" ON)
option(SWICKLE_BUILD_TESTS  "Build the Swickle unit tests"     OFF)

add_subdirectory(src/Swickle)

if(SWICKLE_BUILD_SWICLI)
    add_subdirectory(src/Swicli)
endif()

if(SWICKLE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

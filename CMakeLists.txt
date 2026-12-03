cmake_minimum_required(VERSION 3.10)

project(huffman_compress VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_DEBUG_POSTFIX d)

# Compiler flags
set(CXX_FLAGS
    -g
    -ggdb
    -DCHECK_PTHREAD_RETURN_VALUE
    -D_FILE_OFFSET_BITS=64
    -march=native
    -rdynamic
    -O0 -Wall
    -DDEBUG
)
string(REPLACE ";" " " CMAKE_CXX_FLAGS "${CXX_FLAGS}")

# Output directories
set(EXECUTABLE_OUTPUT_PATH ${CMAKE_SOURCE_DIR}/output/debug/bin)
set(LIBRARY_OUTPUT_PATH ${CMAKE_SOURCE_DIR}/output/debug/lib)

# Source files
file(GLOB_RECURSE SRC_FILES
    ${CMAKE_SOURCE_DIR}/src/*.cc
    ${CMAKE_SOURCE_DIR}/src/*.cpp
    ${CMAKE_SOURCE_DIR}/src/*.cxx
    ${CMAKE_SOURCE_DIR}/src/*.c
)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/inc)
include_directories(${CMAKE_SOURCE_DIR}/extern_inc)
include_directories(${CMAKE_SOURCE_DIR}/src)

# Link directories
link_directories(${CMAKE_SOURCE_DIR}/lib/debug)

# Build targets
add_library(huffman_compress STATIC
    ${SRC_FILES}
)

add_executable(huffman_compress_cli
    ${CMAKE_SOURCE_DIR}/main/main.cc
    ${SRC_FILES}
)

add_executable(huffman_test
    ${CMAKE_SOURCE_DIR}/main/huffman_test.cc
    ${SRC_FILES}
)

# Include dirs for target huffman_compress
target_include_directories(huffman_compress PRIVATE ${CMAKE_SOURCE_DIR}/inc)
target_include_directories(huffman_compress PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(huffman_compress PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Include dirs for target huffman_compress_cli
target_include_directories(huffman_compress_cli PRIVATE ${CMAKE_SOURCE_DIR}/inc)
target_include_directories(huffman_compress_cli PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(huffman_compress_cli PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Include dirs for target huffman_test
target_include_directories(huffman_test PRIVATE ${CMAKE_SOURCE_DIR}/inc)
target_include_directories(huffman_test PRIVATE ${CMAKE_SOURCE_DIR}/extern_inc)
target_include_directories(huffman_test PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Legacy dependencies
target_link_libraries(huffman_compress
    gtest
)
target_link_libraries(huffman_compress_cli
    gtest
)
target_link_libraries(huffman_test
    gtest
)


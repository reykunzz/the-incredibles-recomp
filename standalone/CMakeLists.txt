cmake_minimum_required(VERSION 3.22)
project(rotu_recomp_runtime LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(rotu_runtime STATIC
    src/runtime_stub.cpp
)

target_include_directories(rotu_runtime PUBLIC include)

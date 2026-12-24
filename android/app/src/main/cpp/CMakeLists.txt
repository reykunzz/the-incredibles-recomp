cmake_minimum_required(VERSION 3.22.1)
project("rotu_launcher")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(rotu_launcher SHARED
    native-lib.cpp
)

find_library(log-lib log)

target_link_libraries(rotu_launcher
    ${log-lib}
    dl
)

cmake_minimum_required(VERSION 3.25)
project(rotu_host LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)

add_subdirectory(${AURORA_SRC_DIR} ${CMAKE_BINARY_DIR}/aurora EXCLUDE_FROM_ALL)

if(ANDROID)
  add_library(rotu_host SHARED src/rotu_host.c)
  target_link_options(rotu_host PRIVATE
    "-Wl,-u,SDL_main"
    "-Wl,-u,JNI_OnLoad"
    "-Wl,-u,Java_dev_encounter_aurora_AuroraSurface_nativeSetSurfaceReady"
  )
else()
  add_executable(rotu_host src/rotu_host.c)
endif()

target_link_libraries(rotu_host PRIVATE
  aurora::core
  aurora::gx
  aurora::vi
  aurora::dvd
  aurora::card
  aurora::pad
  aurora::si
  aurora::os
  aurora::gd
  aurora::mtx
  aurora::main
)

if(ANDROID)
  target_link_libraries(rotu_host PRIVATE log android dl)
endif()

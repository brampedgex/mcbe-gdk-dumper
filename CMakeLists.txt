cmake_minimum_required(VERSION 3.31)
project(mcbe_gdk_dumper)

set(CMAKE_CXX_STANDARD 26)

if (NOT WIN32)
    message(FATAL_ERROR "This project must be built with a windows toolchain.")
endif()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_library(mcbe_gdk_dumper_dll SHARED dll/dllmain.cpp)

add_executable(mcbe_gdk_dumper tool/main.cpp)
add_dependencies(mcbe_gdk_dumper mcbe_gdk_dumper_dll)
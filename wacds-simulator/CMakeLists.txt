cmake_minimum_required(VERSION 3.15)
project(WACDS_Simulator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include_directories(include)

file(GLOB SOURCES 
    src/workload.cpp
    src/baseline_scheduler.cpp
    src/wacds_scheduler.cpp
    src/simulator.cpp
    src/main.cpp
)

add_executable(wacds_sim ${SOURCES})

if (MSVC)
    target_compile_options(wacds_sim PRIVATE /W4 /O2)
else()
    target_compile_options(wacds_sim PRIVATE -Wall -Wextra -O3)
endif()

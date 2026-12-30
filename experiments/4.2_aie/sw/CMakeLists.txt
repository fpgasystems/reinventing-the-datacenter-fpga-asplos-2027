######################################################################################
# This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
#
# MIT Licence
# Copyright (c) 2026, Systems Group, ETH Zurich
# All rights reserved.
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:

# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.

# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
######################################################################################
# Host programs of the GEMM, one executable per number format (../gemm/<format>), and of the pattern matching (../pm)
cmake_minimum_required(VERSION 3.16)
project(gemm)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(${CMAKE_CURRENT_LIST_DIR}/../../../common/cmake/artifact.cmake)
add_subdirectory(${CYT_DIR}/sw ${CMAKE_BINARY_DIR}/coyote)

message("*** GEMM and pattern matching on the AI Engine [Software] ***")

find_package(Boost REQUIRED COMPONENTS program_options)
find_package(Threads REQUIRED)

set(GEMM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../gemm)
foreach(FORMAT bf16 i8 i16 i32 fp8)
    add_executable(gemm_${FORMAT} src/main.cpp)
    target_include_directories(gemm_${FORMAT} PRIVATE ${GEMM_DIR}/${FORMAT}/aie ${GEMM_DIR})
    target_link_libraries(gemm_${FORMAT} PRIVATE Coyote Boost::program_options Threads::Threads)
endforeach()
# The int16 graph has two column groups and 6 rows per tile (gemm/i16/aie/config.h), which its gemm_fmt.h does not set
target_compile_definitions(gemm_i16 PRIVATE GEMM_NCG=2 GEMM_RPT=6)

# Sliding-window pattern matching (../pm)
add_executable(pm src/pm.cpp)
target_include_directories(pm PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../pm)
target_link_libraries(pm PRIVATE Coyote Boost::program_options Threads::Threads)

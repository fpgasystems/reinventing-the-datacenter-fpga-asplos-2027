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
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
######################################################################################

# FPGA-initiated 4 KiB read latency of host/DDR memory, V80 only (-DFDEV_NAME=v80)
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(benchmark_ddr_latency)

set(TARGET_MEM "ddr" CACHE STRING "Target memory: ddr or host")

if(NOT FDEV_NAME STREQUAL "v80")
    message(FATAL_ERROR "FDEV_NAME must be v80")
endif()

set(SCLK_F 400)
set(ACLK_F 400)
set(BUILD_OPT 1)

set(EN_STRM 1)
if(TARGET_MEM STREQUAL "ddr")
    set(EN_MEM 1)
    set(CARD_MEM ddr)
    set(N_CARD_AXI 1)
elseif(NOT TARGET_MEM STREQUAL "host")
    message(FATAL_ERROR "TARGET_MEM must be ddr or host")
endif()

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

validation_checks_hw()

load_apps (
    VFPGA_C0_0 "src"
)

create_hw()

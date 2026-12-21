######################################################################################
# This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
# 
# MIT Licence
# Copyright (c) 2025-2026, Systems Group, ETH Zurich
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

# FPGA-initiated reads/writes (Example 7, STRM_CARD + DDR), V80 only:
# on-board DDR, STRM_CARD on two card AXI streams interleaved every 32 KiB.
# Host memory (PCIe RD/WR bars) is measured with the unmodified Coyote Example 7.
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(benchmark_ddr_rd_wr)

if(NOT FDEV_NAME STREQUAL "v80")
    message(FATAL_ERROR "FDEV_NAME must be v80")
endif()

set(SCLK_F 400)
set(ACLK_F 400)
set(N_OUTSTANDING 16)

set(EN_STRM 1)
set(EN_MEM 1)
set(CARD_MEM ddr)
set(N_CARD_AXI 2)

set(N_REGIONS 1)
set(BUILD_OPT 1)

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

validation_checks_hw()

load_apps (
    VFPGA_C0_0 "src"
)

create_hw()

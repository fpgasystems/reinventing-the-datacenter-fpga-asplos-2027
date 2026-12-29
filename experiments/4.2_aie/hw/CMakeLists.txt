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

# Number format of the GEMM, i.e., the graph of ../gemm/<GEMM_FORMAT>/aie
set(GEMM_FORMAT "" CACHE STRING "Number format of the GEMM: bf16, i8, i16, i32 or fp8")

# CMake configuration
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(test)
message("*** GEMM ${GEMM_FORMAT} on the AI Engine [Hardware] ***")

if(NOT GEMM_FORMAT MATCHES "^(bf16|i8|i16|i32|fp8)$")
    message(FATAL_ERROR "GEMM_FORMAT must be bf16, i8, i16, i32 or fp8")
endif()

# VCK5000 only; the AI Engine is part of the static layer, so EN_AIE needs the static flow
if(NOT FDEV_NAME STREQUAL "vck5000")
    message(FATAL_ERROR "FDEV_NAME must be vck5000")
endif()
set(BUILD_STATIC 1)
set(BUILD_SHELL 0)
set(EN_SHELL_PBLOCK 0)
set(VCK5000_DDR_LAYOUT performance)

# The software converts cycles with a fixed 4 ns period (CLOCK_PERIOD_NS)
set(ACLK_F 250)

# One vFPGA with 8 card streams and 8 AI Engine streams per direction; the host streams are only needed to migrate the buffers to the card
set(N_REGIONS 1)
set(EN_STRM 1)
set(EN_MEM 1)
set(N_CARD_AXI 8)
set(EN_AIE 1)
set(N_AIE_AXI 8)

# Confirm that the selected options are allowed
validation_checks_hw()

# One vFPGA from two folders: the PL part (src) and the graph (../gemm/<format>/aie/graph.h)
load_apps (
    VFPGA_C0_0 "src ../gemm/${GEMM_FORMAT}"
)

# Create the hardware project
create_hw()

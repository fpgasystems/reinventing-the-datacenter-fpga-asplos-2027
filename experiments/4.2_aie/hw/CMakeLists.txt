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
# The GEMM of 4.2_aie: one vFPGA with 8 card streams and 8 AI Engine streams in each direction (src/), and the graph of one number
# format (../gemm/<GEMM_FORMAT>/aie), which Coyote places on the AI Engine and which starts with the card. Coyote: d0a12c5d with
# ../../4.1_arm/coyote_patches (../../4.1_arm/scripts/setup_exact_coyote.sh)
cmake_minimum_required(VERSION 3.16)
set(CYT_DIR ${CMAKE_CURRENT_LIST_DIR}/../../4.1_arm/paper_coyote CACHE PATH "Coyote worktree of ../../4.1_arm/scripts/setup_exact_coyote.sh")
include(${CMAKE_CURRENT_LIST_DIR}/../../../common/cmake/artifact.cmake)

# The VCK5000 only has the static flow
set(FDEV_NAME "vck5000" CACHE STRING "FPGA device")
set(BUILD_STATIC 1 CACHE STRING "Static flow")
set(BUILD_SHELL 0 CACHE STRING "Shell flow")
set(EN_SHELL_PBLOCK 0 CACHE STRING "Shell floorplan")
set(GEMM_FORMAT "" CACHE STRING "Number format of the GEMM: bf16, i8, i16, i32 or fp8")
find_package(CoyoteHW REQUIRED)

project(gemm)
message("*** GEMM ${GEMM_FORMAT} on the AI Engine [Hardware] ***")

if(NOT FDEV_NAME STREQUAL "vck5000")
    message(FATAL_ERROR "FDEV_NAME must be vck5000")
endif()
if(NOT GEMM_FORMAT MATCHES "^(bf16|i8|i16|i32|fp8)$")
    message(FATAL_ERROR "GEMM_FORMAT must be bf16, i8, i16, i32 or fp8")
endif()

# The host streams are only needed to migrate the buffers to the card
set(EN_STRM 1)
set(EN_MEM 1)
set(N_CARD_AXI 8)
set(EN_AIE 1)
set(N_AIE_AXI 8)
set(N_REGIONS 1)

validation_checks_hw()

# One app of two folders: the vFPGA (src) and the graph (../gemm/<format>/aie/graph.h)
load_apps (
    VFPGA_C0_0 "src ../gemm/${GEMM_FORMAT}"
)

create_hw()

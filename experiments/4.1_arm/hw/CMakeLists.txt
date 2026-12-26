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
# The hardware of 4.1_arm and 4.2_aie: one vFPGA with 8 card streams and 8 AI Engine streams in each direction (the GEMM), with Linux
# on the ARM processors. Coyote: the paper's, f0a9c7ca with ../../4.1_arm/coyote_patches (../../4.1_arm/scripts/setup_exact_coyote.sh)
cmake_minimum_required(VERSION 3.16)
set(CYT_DIR ${CMAKE_CURRENT_LIST_DIR}/../paper_coyote CACHE PATH "Coyote worktree of scripts/setup_exact_coyote.sh")
include(${CMAKE_CURRENT_LIST_DIR}/../../../common/cmake/artifact.cmake)

# The VCK5000 only has the static flow
set(FDEV_NAME "vck5000" CACHE STRING "FPGA device")
set(BUILD_STATIC 1 CACHE STRING "Static flow")
set(BUILD_SHELL 0 CACHE STRING "Shell flow")
set(EN_SHELL_PBLOCK 0 CACHE STRING "Shell floorplan")
find_package(CoyoteHW REQUIRED)

project(arm)
message("*** Linux on the Arm cores with the memory benchmarks [Hardware] ***")

if(NOT FDEV_NAME STREQUAL "vck5000")
    message(FATAL_ERROR "FDEV_NAME must be vck5000")
endif()

# Arm cores with Linux (PetaLinux of the Vivado release), whose root file system has the benchmarks of ../arm in /usr/bin.
# EN_ARM needs a vFPGA with a control window: Example 17's latency vFPGA, which has one host and one card stream (unused).
set(N_REGIONS 1)
set(EN_STRM 1)
set(EN_MEM 1)
set(N_CARD_AXI 1)
set(EN_ARM 1)
set(ARM_CTRL_VFPGA_0_OFFSET 0x0)
set(ARM_CTRL_VFPGA_0_SIZE 0x1000)
set(ARM_IRQ_0_VFPGA 0)
set(BUILD_LINUX 1)
set(ARM_APP_DIR ${CMAKE_CURRENT_LIST_DIR}/../arm)

validation_checks_hw()

load_apps (
    VFPGA_C0_0 "../paper_coyote/examples/17_arm_cores/hw/src/latency"
)

create_hw()

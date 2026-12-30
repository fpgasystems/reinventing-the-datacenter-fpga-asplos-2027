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
# The sliding-window pattern matching (Table 8): one vFPGA with one host stream and one AI Engine stream in each direction (src), and the
# graph of ../aie, a chain of all 400 AI Engine cores

# CMake configuration
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(test)
message("*** Sliding-window pattern matching on the AI Engine [Hardware] ***")

# VCK5000 only; the AI Engine is part of the static layer, so EN_AIE needs the static flow
if(NOT FDEV_NAME STREQUAL "vck5000")
    message(FATAL_ERROR "FDEV_NAME must be vck5000")
endif()
set(BUILD_STATIC 1)
set(BUILD_SHELL 0)
set(EN_SHELL_PBLOCK 0)

# The software converts cycles with a fixed 4 ns period (CLOCK_PERIOD_NS)
set(ACLK_F 250)

# One vFPGA; the stream comes from host memory and the SSDs go back to it
set(N_REGIONS 1)
set(EN_STRM 1)
set(EN_AIE 1)
set(N_AIE_AXI 1)

# The AI Engine at 1.25 GHz, the most the -2MP part allows (Coyote's default is 1 GHz)
set(AIE_F 1250)

# Confirm that the selected options are allowed
validation_checks_hw()

# One vFPGA from two folders: the PL part (src) and the graph (../aie/graph.h)
load_apps (
    VFPGA_C0_0 "src .."
)

# Create the hardware project
create_hw()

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
# VCK5000 card memory benchmark of Coyote PR #228 (scripts/vck5000/perf_card), for the VCK5000 DDR bars of Fig. 1b
# Number of card streams (up to 8); each one is read and written independently. 8: the PR's reported run
set(N_CARD_AXI 8 CACHE STRING "Number of memory streams")

# CMake configuration
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(test)
message("*** Card memory benchmark [Hardware] ***")

# VCK5000 only: no prebuilt static layer and no floorplan
if(NOT FDEV_NAME STREQUAL "vck5000")
    message(FATAL_ERROR "FDEV_NAME must be vck5000")
endif()
set(BUILD_STATIC 1)
set(BUILD_SHELL 0)
set(EN_SHELL_PBLOCK 0)
set(VCK5000_DDR_LAYOUT performance)

# The software converts cycles with a fixed 4 ns period (CLOCK_PERIOD_NS)
set(ACLK_F 250)

# Card streams; the host streams are only needed to migrate the buffers to the card
set(EN_MEM 1)
set(EN_STRM 1)

# Number of vFPGAs (user applications)
set(N_REGIONS 1)

# Confirm that the selected options are allowed
validation_checks_hw()

# Load a user application in Configuration #0, Region #0
load_apps (
    VFPGA_C0_0 "src"
)

# Create the hardware project
create_hw()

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

# Example 7 (FPGA-initiated reads/writes) on card memory (STRM_CARD), V80 HBM: Table 1 RD and WR
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(example_07_perf_fpga)
message("*** Coyote Example 7: Data Movement Initiated by the FPGA [Hardware] ***")

# Enables host stream
set(EN_STRM 1)

# Number of vFPGAs (user applications)
set(N_REGIONS 1)

# HBM
set(EN_MEM 1)
set(N_CARD_AXI 1)
set(HBM_IMPL "block")

# Clock frequencies (MHz)
set(SCLK_F 200)
set(ACLK_F 200)

# Better timing closure; place_design as in the paper's build (Vivado 2025.2), the other steps are the BUILD_OPT defaults
set(BUILD_OPT 1)
set(PLACE_DIRECTIVE AggressiveExplore)
set(PLACE_SUBDIRECTIVE "Floorplan.ExtraTimingOpt.high;Floorplan.ExtraTimingUpdate;GPlace.ExtraTimingOpt.high;GPlace.ExtraTimingUpdate;DPlace.ExtraTimingOpt.high;DPlace.ExtraTimingUpdate")

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

# Confirm that the selected options are allowed
validation_checks_hw()

# Load a user application in Configuration #0, Region #0
load_apps (
    VFPGA_C0_0 "src"
)

# Create the hardware project
create_hw()

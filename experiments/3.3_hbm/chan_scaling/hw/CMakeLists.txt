######################################################################################
# This file is part of Coyote <https://github.com/fpgasystems/Coyote>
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

# HBM read scaling (Fig. 3a): 4 vFPGAs x 7 card AXI streams = 28 HBM NMUs (V80, block HBM)
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(hbm_block_benchmark)

# Enable HBM with "block" implementation
set(EN_MEM 1)
set(HBM_IMPL "block")

set(N_REGIONS 4)
set(N_CARD_AXI 7)

# Register stages
set(NR_SH_S0 2)
set(NR_SH_S1 2)
set(NR_DC_S0 0)
set(NR_DC_S1 0)

# Clock frequencies (MHz)
set(SCLK_F 200)
set(ACLK_F 200)
set(HCLK_F 400)

# Better timing closure; place_design as in the paper's build (Vivado 2025.2), the other steps are the BUILD_OPT defaults
set(BUILD_OPT 1)
set(PLACE_DIRECTIVE AggressiveExplore)
set(PLACE_SUBDIRECTIVE "Floorplan.ExtraTimingUpdate;GPlace.ForceSpreading.high;GPlace.ExtraTimingUpdate;DPlace.ReducePinDensity.high;DPlace.ExtraTimingOpt.high;DPlace.ExtraTimingUpdate")

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

# Reduce outstanding to reduce congestion while still saturating throughput
set(N_OUTSTANDING 4)

validation_checks_hw()

load_apps(
    VFPGA_C0_0 "src"
    VFPGA_C0_1 "src"
    VFPGA_C0_2 "src"
    VFPGA_C0_3 "src"
)

create_hw()

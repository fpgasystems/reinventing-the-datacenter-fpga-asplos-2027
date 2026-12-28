######################################################################################
# This file is part of Coyote <https://github.com/fpgasystems/Coyote>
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

# Pass-through vFPGA (host memory => vFPGA => host memory) for the PCIe benchmark
# Presets, selected by FDEV_NAME:
#   u55c: u55c_g3x16, XDMA Gen3x16, 250 MHz (default clocks)
#   v80:  v80_g4x16,  QDMA Gen4x16, 410 MHz
#   v80 with -DPCIE_BIFURCATED=1: v80_2xg5x8, two QDMA Gen5x8 (two shells), 410 MHz
#   vck5000: vck5000_g4x8, CPM4 QDMA Gen4x8, 250 MHz (the static layer is fixed at 250); EN_PR=0 (default) and the
#            build flags below, as the VCK5000 requires. Only for the VCK5000 PCIe R+W bar of Fig. 1b (3.2_ddr)
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(test)

set(EN_STRM 1)
set(N_REGIONS 1)
set(BUILD_OPT 1)

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

if(FDEV_NAME STREQUAL "v80")
    if(PCIE_BIFURCATED)
        set(PCIE_GEN 5)
    else()
        set(PCIE_GEN 4)
    endif()
    set(SCLK_F 410)
    set(ACLK_F 410)
    set(NCLK_F 410)
    set(UCLK_F 410)
    set(PLACE_DIRECTIVE AggressiveExplore)
    set(PLACE_SUBDIRECTIVE "Floorplan.ExtraTimingOpt.high;Floorplan.ExtraTimingUpdate;GPlace.ExtraTimingOpt.high;GPlace.ExtraTimingUpdate;DPlace.ExtraTimingOpt.high;DPlace.ExtraTimingUpdate")
    if(PCIE_BIFURCATED)
        set(PNR_OVERCONSTRAIN 0.10)
        set(OPT_DIRECTIVE ExploreWithRemap)
    else()
        set(PNR_OVERCONSTRAIN 0.15)
    endif()
elseif(FDEV_NAME STREQUAL "vck5000")
    set(PCIE_GEN 4)
    set(ACLK_F 250)
endif()

validation_checks_hw()

load_apps (
    VFPGA_C0_0 "src"
)

create_hw()

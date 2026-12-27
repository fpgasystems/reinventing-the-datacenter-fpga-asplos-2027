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

# HBM read benchmark (Fig. 3b): the vFPGA issues all reads to one HBM NMU itself, with a configurable stride
# Address map: -DHBM_ADDR_MAP=coyote_block (Map A, default for block HBM) or -DHBM_ADDR_MAP=row_bank_column_bgo (Map B)
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(test)
message("*** HBM Read Benchmark — FPGA-driven stride sweep ***")

set(FDEV_NAME "v80")

# Clock frequencies (MHz)
set(SCLK_F 200)
set(ACLK_F 200)

# HBM / card memory
set(N_REGIONS 1)
set(EN_MEM 1)
set(N_CARD_AXI 1)
set(HBM_IMPL "block")

# 64 in-flight requests to saturate HBM
set(N_OUTSTANDING 64)

# Card memory packetization; requests are at most 4 KiB
set(PMTU_CARD 4096)

# Better timing closure
set(BUILD_OPT 1)
set(PLACE_DIRECTIVE AggressiveExplore)
set(PLACE_SUBDIRECTIVE "Floorplan.ExtraTimingOpt.high;Floorplan.ExtraTimingUpdate;GPlace.ExtraTimingOpt.high;GPlace.ExtraTimingUpdate;DPlace.ExtraTimingOpt.high;DPlace.ExtraTimingUpdate")

set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

validation_checks_hw()

load_apps(
    VFPGA_C0_0 "src"
)

create_hw()

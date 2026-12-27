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

# Coyote: -DPAPER_EXACT=1 uses the paper's, other/freq-experiments at 33efd41f (scripts/setup_exact_coyote.sh);
# the default is the artifact's coyote/ submodule
cmake_minimum_required(VERSION 3.5)
set(PAPER_EXACT 0 CACHE BOOL "Build on the paper's Coyote (33efd41f)")
if(PAPER_EXACT)
    set(CYT_DIR ${CMAKE_CURRENT_LIST_DIR}/../../../paper_coyote/vivado_versions CACHE PATH "Coyote worktree at 33efd41f")
endif()
include(${CMAKE_CURRENT_LIST_DIR}/../../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(test)

# Target application
set(TARGET_APP "aes_encryption" CACHE STRING "Application to build (aes_encryption, perf_local, perf_rdma)")

set(SUPPORTED_APPS "aes_encryption" "perf_local" "perf_rdma")
if(NOT TARGET_APP IN_LIST SUPPORTED_APPS)
    message(FATAL_ERROR "Application '${TARGET_APP}' is not supported. Supported: ${SUPPORTED_APPS}")
endif()

# Per-application configuration
if(TARGET_APP STREQUAL "perf_local")
    set(EN_MEM 1)
    set(N_REGIONS 3)
elseif(TARGET_APP STREQUAL "aes_encryption")
    set(N_REGIONS 8)
elseif(TARGET_APP STREQUAL "perf_rdma")
    set(N_REGIONS 3)
    set(N_STRM_AXI 2)
    set(EN_RDMA 1)
endif()

# Build with optimizations for timing closure
set(BUILD_OPT 1)

# The artifact's Coyote places with AggressiveExplore by default; the paper builds used Auto_1 (their logs)
if(NOT PAPER_EXACT)
    set(PLACE_DIRECTIVE "Auto_1")
endif()

# HLS clock uncertainty of the paper builds
set(HLS_CLOCK_UNCERTAINTY 18)

# Rebuild static layer, to remove artificial shell floorplan which can complicate timing closure
set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

# Confirm that the selected options are allowed
validation_checks_hw()

# Load vFPGA source code
if(TARGET_APP STREQUAL "perf_local")
    load_apps(
        VFPGA_C0_0 "../apps/perf_local"
        VFPGA_C0_1 "../apps/perf_local"
        VFPGA_C0_2 "../apps/perf_local"
    )
elseif(TARGET_APP STREQUAL "aes_encryption")
    load_apps(
        VFPGA_C0_0 "../apps/aes_encryption"
        VFPGA_C0_1 "../apps/aes_encryption"
        VFPGA_C0_2 "../apps/aes_encryption"
        VFPGA_C0_3 "../apps/aes_encryption"
        VFPGA_C0_4 "../apps/aes_encryption"
        VFPGA_C0_5 "../apps/aes_encryption"
        VFPGA_C0_6 "../apps/aes_encryption"
        VFPGA_C0_7 "../apps/aes_encryption"
    )
elseif(TARGET_APP STREQUAL "perf_rdma")
    load_apps(
        VFPGA_C0_0 "../apps/perf_rdma"
        VFPGA_C0_1 "../apps/perf_rdma"
        VFPGA_C0_2 "../apps/perf_rdma"
    )
endif()

# Create the hardware project
create_hw()

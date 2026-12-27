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

# Coyote: -DPAPER_EXACT=1 uses the paper's, other/freq-experiments at b9f18263 (scripts/setup_exact_coyote.sh);
# the default is the artifact's coyote/ submodule
cmake_minimum_required(VERSION 3.5)
set(PAPER_EXACT 0 CACHE BOOL "Build on the paper's Coyote (b9f18263)")
if(PAPER_EXACT)
    set(CYT_DIR ${CMAKE_CURRENT_LIST_DIR}/../../paper_coyote/design_randomness CACHE PATH "Coyote worktree at b9f18263")
endif()
include(${CMAKE_CURRENT_LIST_DIR}/../../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(test)

# Target application
set(TARGET_APP "aes_encryption" CACHE STRING "Application to build (aes_encryption, perf_local)")

set(SUPPORTED_APPS "aes_encryption" "perf_local")
if(NOT TARGET_APP IN_LIST SUPPORTED_APPS)
    message(FATAL_ERROR "Application '${TARGET_APP}' is not supported. Supported: ${SUPPORTED_APPS}")
endif()

# Per-application configuration
if(TARGET_APP STREQUAL "perf_local")
    if(FDEV_NAME STREQUAL "v80")
        set(EN_MEM 0)
        set(SCLK_F 350)
        set(ACLK_F 350)
        set(N_REGIONS 2)
    else()
        set(EN_MEM 1)
        set(SCLK_F 250)
        set(ACLK_F 250)
        set(N_REGIONS 3)
    endif()
elseif(TARGET_APP STREQUAL "aes_encryption")
    if(FDEV_NAME STREQUAL "v80")
        set(N_REGIONS 7)
        set(SCLK_F 280)
        set(ACLK_F 280)
    else()
        set(N_REGIONS 6)
    endif()
endif()

# Effort: high (BUILD_OPT=1) or low; by default, that of the paper builds (high for perf_local, low for aes_encryption)
set(EFFORT "" CACHE STRING "Implementation effort: high or low (default: that of the paper builds of the app)")
if(EFFORT STREQUAL "")
    if(TARGET_APP STREQUAL "aes_encryption")
        set(EFFORT "low")
    else()
        set(EFFORT "high")
    endif()
endif()
if(NOT EFFORT MATCHES "^(high|low)$")
    message(FATAL_ERROR "EFFORT must be high or low, not '${EFFORT}'.")
endif()
if(EFFORT STREQUAL "high")
    set(BUILD_OPT 1)
else()
    set(BUILD_OPT 0)
endif()

# The artifact's Coyote picks other directives by default; these reproduce the flow of the paper builds (their logs)
if(NOT PAPER_EXACT)
    if(EFFORT STREQUAL "high")
        set(OPT_DIRECTIVE "Explore")
        if(FDEV_NAME STREQUAL "v80")
            set(PLACE_DIRECTIVE "AggressiveExplore")
            set(PLACE_SUBDIRECTIVE "Floorplan.ExtraTimingOpt.high;Floorplan.ExtraTimingUpdate;GPlace.ExtraTimingOpt.high;GPlace.ExtraTimingUpdate;DPlace.ExtraTimingOpt.high;DPlace.ExtraTimingUpdate")
        else()
            set(PLACE_DIRECTIVE "Auto_1")
        endif()
    else()
        set(OPT_DIRECTIVE "Default")
        set(ROUTE_PHYS_OPT_DIRECTIVE "Default")
    endif()
endif()

# Full static rebuild to remove shell floorplan bias on timing closure
set(BUILD_SHELL 0)
set(BUILD_STATIC 1)
set(EN_SHELL_PBLOCK 0)

# Confirm that the selected options are allowed
validation_checks_hw()

# Load vFPGA source code
if(TARGET_APP STREQUAL "perf_local")
    if(FDEV_NAME STREQUAL "v80")
        load_apps(
            VFPGA_C0_0 "apps/perf_local"
            VFPGA_C0_1 "apps/perf_local"
        )
    else()
        load_apps(
            VFPGA_C0_0 "apps/perf_local"
            VFPGA_C0_1 "apps/perf_local"
            VFPGA_C0_2 "apps/perf_local"
        )
    endif()
elseif(TARGET_APP STREQUAL "aes_encryption")
    if(FDEV_NAME STREQUAL "v80")
        load_apps(
            VFPGA_C0_0 "apps/aes_encryption"
            VFPGA_C0_1 "apps/aes_encryption"
            VFPGA_C0_2 "apps/aes_encryption"
            VFPGA_C0_3 "apps/aes_encryption"
            VFPGA_C0_4 "apps/aes_encryption"
            VFPGA_C0_5 "apps/aes_encryption"
            VFPGA_C0_6 "apps/aes_encryption"
        )
    else()
        load_apps(
            VFPGA_C0_0 "apps/aes_encryption"
            VFPGA_C0_1 "apps/aes_encryption"
            VFPGA_C0_2 "apps/aes_encryption"
            VFPGA_C0_3 "apps/aes_encryption"
            VFPGA_C0_4 "apps/aes_encryption"
            VFPGA_C0_5 "apps/aes_encryption"
        )
    endif()
endif()

# Create the hardware project
create_hw()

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

cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)
project(test)

# Configuration variables
set(LUT_K 200 CACHE STRING "vFPGA floorplan size in kLUTs (approximate)")
set(TARGET_APP "aes" CACHE STRING "Application to load (e.g., aes, hyperloglog)")

# Define supported applications
set(SUPPORTED_APPS "aes" "hll" "dist")
if(NOT TARGET_APP IN_LIST SUPPORTED_APPS)
    message(FATAL_ERROR "Application '${TARGET_APP}' is not supported. Supported: ${SUPPORTED_APPS}")
endif()

# Define supported boards
set(SUPPORTED_BOARDS "v80" "u55c")
if(NOT FDEV_NAME IN_LIST SUPPORTED_BOARDS)
    message(FATAL_ERROR "Board '${FDEV_NAME}' is not supported for this benchmark")
endif()

# Validate floorplan size
if(NOT LUT_K EQUAL 200 AND NOT LUT_K EQUAL 400 AND NOT LUT_K EQUAL 600 AND NOT LUT_K EQUAL 800)
    message(FATAL_ERROR "Unsupported LUT_K: ${LUT_K}. Use 200, 400, 600, or 800.")
endif()

# Increase N_AXI to increase app replicas, increasing resource consumption
if(TARGET_APP STREQUAL "aes")
    set(N_STRM_AXI 3)
elseif(TARGET_APP STREQUAL "hll")
    set(N_STRM_AXI 1)
elseif(TARGET_APP STREQUAL "dist")
    set(N_STRM_AXI 5)
endif()

# Set paths based on validated inputs
set(FPLAN_PATH "${CMAKE_SOURCE_DIR}/floorplans/fplan_${FDEV_NAME}_${LUT_K}k.xdc")
set(APP_PATH "apps/${TARGET_APP}")

# Debug print
message(STATUS "--- Configuration ---")
message(STATUS "Application:    ${TARGET_APP}")
message(STATUS "Floorplan size: ${LUT_K}k LUTs")
message(STATUS "AXI Streams:    ${N_STRM_AXI}")
message(STATUS "Floorplan path: ${FPLAN_PATH}")

# Enable vFPGA reconfiguration and disable shell reconfiguration
set(EN_PR 1)
set(EN_SHELL_PBLOCK 0)

# Ensure static frequency on the V80 matches U55C
set(SCLK_F 250)
set(BUILD_SHELL 0)
set(BUILD_STATIC 1)

# Reduce shell frequency and build with optimizations to aid timing closure
set(ACLK_F 100)
set(BUILD_OPT 1)

set(OPT_DIRECTIVE "Explore")

# Workaround for a Vivado bug: in this config, the placer sometimes picks directive "Explore"
# with Auto_1 which for some reason stalls. Anyway, use any other directive, which doesn't 
# affect bitstream siz or reconfiguration latency.
if(FDEV_NAME STREQUAL "u55c" AND TARGET_APP STREQUAL "dist" AND LUT_K EQUAL 400)
    set(PLACE_DIRECTIVE "AltSpreadLogic_low")
endif()

# As in the paper's builds: end-of-startup time 250000 and uncompressed images next to the compressed ones (default)
set(EOS_TIME 250000)
set(UNCOMPRESSED_BITSTREAM 1)

if(FDEV_NAME STREQUAL "v80")
    set(PCIE_GEN 5)
endif()

validation_checks_hw()

load_apps (
    VFPGA_C0_0 ${APP_PATH}
)

create_hw()

######################################################################################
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

# Coyote vFPGA with one libstf Dictionary, for the crossbar sweep (Fig. 6).
# Built with the Coyote commit that libstf pins (libstf/coyote), not with the artifact's coyote/.
cmake_minimum_required(VERSION 3.16)

set(CYT_DIR "${CMAKE_SOURCE_DIR}/../libstf/coyote")
list(APPEND CMAKE_MODULE_PATH "${CYT_DIR}/cmake")
find_package(CoyoteHW REQUIRED)

project(crossbar_dictionary)

# Dictionary lanes (8 in the paper), value width in bits, ports (= banks, power of two)
set(NUM_ELEMENTS 8 CACHE STRING "Dictionary lanes")
set(VALUE_WIDTH 8 CACHE STRING "Value width in bits")
set(NUM_PORTS 2 CACHE STRING "Dictionary ports")

# Shell configuration of libstf's hardware/CMakeLists.txt
set(N_REGIONS 1)
set(EN_STRM 1)
set(N_STRM_AXI 4)
set(TLBL_BITS 30)

validation_checks_hw()

# Coyote reads <dir>/vfpga_top.svh and <dir>/hdl/; assemble <dir> in the build tree
# from libstf's HDL and the configured top.
file(COPY "${CMAKE_SOURCE_DIR}/../libstf/hardware/src/hdl" DESTINATION "${CMAKE_BINARY_DIR}/vfpga")
configure_file(src/vfpga_top.svh.in "${CMAKE_BINARY_DIR}/vfpga/vfpga_top.svh" @ONLY)
file(RELATIVE_PATH VFPGA_DIR "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/vfpga")

load_apps (
    VFPGA_C0_0 "${VFPGA_DIR}"
)

create_hw()

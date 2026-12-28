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

# CMake configuration
cmake_minimum_required(VERSION 3.16)
include(${CMAKE_SOURCE_DIR}/../../../common/cmake/artifact.cmake)
find_package(CoyoteHW REQUIRED)

project(test)
message("*** Linux on the Arm cores with memory benchmarks [Hardware] ***")

set(FDEV_NAME "vck5000")
set(BUILD_STATIC 1)
set(BUILD_SHELL 0)
set(EN_SHELL_PBLOCK 0)

# One vFPGA with a host and a card stream
set(N_REGIONS 1)
set(EN_STRM 1)
set(EN_MEM 1)
set(N_CARD_AXI 1)

# Arm cores: a 4 KiB control window and an interrupt line for the vFPGA (EN_ARM needs at least one)
set(EN_ARM 1)
set(ARM_CTRL_VFPGA_0_OFFSET 0x0)
set(ARM_CTRL_VFPGA_0_SIZE 0x1000)
set(ARM_IRQ_0_VFPGA 0)

# Linux for the Arm cores (needs PetaLinux of the same release as Vivado, sourced), with the benchmarks of ../arm in /usr/bin
set(BUILD_LINUX 1)
set(ARM_APP_DIR ${CMAKE_SOURCE_DIR}/../arm)

# Confirm that the selected options are allowed
validation_checks_hw()

# The benchmarks only run on the Arm cores and do not use the vFPGA; it is the latency vFPGA of Coyote's Example 15.
# load_apps() takes folders relative to this one
file(RELATIVE_PATH VFPGA_DIR ${CMAKE_SOURCE_DIR} ${CYT_DIR}/examples/15_arm_cores/hw/src/latency)
load_apps (
    VFPGA_C0_0 "${VFPGA_DIR}"
)

# Create the hardware project
create_hw()

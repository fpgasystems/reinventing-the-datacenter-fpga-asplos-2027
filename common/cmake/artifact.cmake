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

# Locates Coyote for the artifact's hw/ and sw/ projects.
# CYT_DIR defaults to the coyote/ submodule; override with -DCYT_DIR=<path>
# (e.g. a Coyote worktree on a feature branch).
# Usage: include(<relative path to>/common/cmake/artifact.cmake) before find_package(CoyoteHW).

get_filename_component(ARTIFACT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(CYT_DIR "${ARTIFACT_ROOT}/coyote" CACHE PATH "Coyote source tree")
get_filename_component(CYT_DIR "${CYT_DIR}" ABSOLUTE)

if(NOT EXISTS "${CYT_DIR}/cmake/FindCoyoteHW.cmake")
    message(FATAL_ERROR "CYT_DIR='${CYT_DIR}' is not a Coyote tree. "
                        "Run 'git submodule update --init --recursive' or pass -DCYT_DIR=<path>.")
endif()

list(APPEND CMAKE_MODULE_PATH "${CYT_DIR}/cmake")
message(STATUS "Coyote: ${CYT_DIR}")

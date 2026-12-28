#!/bin/bash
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

# Clones the memory benchmarks into arm/src/, at the commits used in the paper; the hardware build compiles them into the
# root file system of Linux on the Arm cores (CMakeLists.txt, build.sh), and run_bf2.sh builds them natively. Downloads from GitHub.
#   bash arm/fetch_benchmarks.sh

set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/src"
if [ -e "$SRC" ]; then
  echo "Error: $SRC exists; remove it (rm -rf arm/src) to fetch the benchmarks again" >&2
  exit 1
fi

git clone https://github.com/ssvb/tinymembench.git "$SRC/tinymembench"
git -C "$SRC/tinymembench" checkout a2cf6d7e382e3aea1eb39173174d9fa28cad15f3
git clone https://github.com/google/multichase.git "$SRC/multichase"
git -C "$SRC/multichase" checkout 6e10f1c09eeee8a9dcb8807282eadd9eca39b710
git clone https://github.com/ARM-software/meabo.git "$SRC/meabo"
git -C "$SRC/meabo" checkout 8996427bbcad99e721a4f75fdb53a8a980757c5c

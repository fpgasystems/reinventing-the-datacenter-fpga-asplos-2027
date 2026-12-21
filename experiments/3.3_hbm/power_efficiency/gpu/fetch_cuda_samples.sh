#!/usr/bin/env bash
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

# Fetch NVIDIA cuda-samples v11.8, apply bandwidthTest.patch (sustained D2D mode:
# --duration/--warmup/--size) and build bandwidthTest. Downloads from GitHub.
#   bash gpu/fetch_cuda_samples.sh <dir> <SMS>     # SMS: 89 = L4, 90 = H100
# Binary: <dir>/Samples/1_Utilities/bandwidthTest/bandwidthTest

set -euo pipefail

PATCH="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/bandwidthTest.patch"
DIR=$1
SMS=$2

git clone --depth 1 --branch v11.8 https://github.com/NVIDIA/cuda-samples.git "$DIR"
git -C "$DIR" apply "$PATCH"
make -C "$DIR/Samples/1_Utilities/bandwidthTest" SMS="$SMS"

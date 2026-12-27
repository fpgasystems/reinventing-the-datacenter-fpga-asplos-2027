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


# Creates two worktrees of the coyote/ submodule with the paper's Coyote (branch other/freq-experiments):
#   paper_coyote/vivado_versions:   33efd41f (Table 3; vivado_versions/ with -DPAPER_EXACT=1)
#   paper_coyote/design_randomness: b9f18263 (Table 4: 33efd41f + RANDOM_VAR; design_randomness/ with -DPAPER_EXACT=1)
# Usage: bash scripts/setup_exact_coyote.sh
set -euo pipefail

EXP_DIR=$(cd "$(dirname "$0")/.." && pwd)
CYT=$(git -C "$EXP_DIR" rev-parse --show-toplevel)/coyote
TABLE3_COMMIT=33efd41f1e7dbb49e8e209700fb2aa15d87e7161
TABLE4_COMMIT=b9f18263bebe5b78f2a0a069cb73197621243f63

git -C "$CYT" cat-file -e "$TABLE4_COMMIT^{commit}" 2>/dev/null || git -C "$CYT" fetch origin other/freq-experiments
git -C "$CYT" worktree add --detach "$EXP_DIR/paper_coyote/vivado_versions" "$TABLE3_COMMIT"
git -C "$CYT" worktree add --detach "$EXP_DIR/paper_coyote/design_randomness" "$TABLE4_COMMIT"
# The network stack (Table 3 RDMA builds) is a nested submodule
git -C "$EXP_DIR/paper_coyote/vivado_versions" submodule update --init --recursive
git -C "$EXP_DIR/paper_coyote/design_randomness" submodule update --init --recursive

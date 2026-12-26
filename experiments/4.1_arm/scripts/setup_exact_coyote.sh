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

# Creates paper_coyote/, a worktree of the coyote/ submodule with the Coyote of 4.1_arm and 4.2_aie:
#   d0a12c5d (feature/arm-cores, pull request #332: Arm cores of the Versal cards) with coyote_patches/ applied, one commit each:
#   0001 and 0002 fix the static and shell synthesis of the Versal builds, 0003 boots Linux on the VCK5000 (UART console),
#   0004 keeps the full image when the static design cannot be locked, 0005 writes the XSA of Linux with its hardware handoff,
#   0006 lets root log in on the console
# Usage: bash scripts/setup_exact_coyote.sh
set -euo pipefail

EXP_DIR=$(cd "$(dirname "$0")/.." && pwd)
CYT=$(git -C "$EXP_DIR" rev-parse --show-toplevel)/coyote
COMMIT=d0a12c5d374cd1be5700771b71e5d42304f1abec

git -C "$CYT" cat-file -e "$COMMIT^{commit}" 2>/dev/null || git -C "$CYT" fetch origin feature/arm-cores
git -C "$CYT" worktree add --detach "$EXP_DIR/paper_coyote" "$COMMIT"
git -C "$EXP_DIR/paper_coyote" -c user.name=artifact -c user.email=artifact@localhost am -q --whitespace=nowarn \
    "$EXP_DIR"/coyote_patches/*.patch
git -C "$EXP_DIR/paper_coyote" log --oneline -7

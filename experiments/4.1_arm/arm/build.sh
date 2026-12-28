#!/bin/sh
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

# Builds the memory benchmarks with their own Makefiles; CC, CFLAGS and LDFLAGS come from the
# PetaLinux build (CMakeLists.txt). Usage: build.sh <sources of fetch_benchmarks.sh> <build folder>
set -e
S=$1
B=$2
for p in tinymembench multichase meabo; do
    mkdir -p "$B/$p.src"
    # -m: the copies are newer than the programs of an earlier build, which are therefore built again
    tar -C "$S/$p" --exclude=.git -cf - . | tar -C "$B/$p.src" -xmf -
done
export MAKEFLAGS=
# tinymembench links with CFLAGS only: the linker flags of the build (GNU hash, checked by Yocto) go there
make -C "$B/tinymembench.src" CFLAGS="$CFLAGS $LDFLAGS"
# The CPU features must not come from the build host (the Cortex-A72 is ARMv8.0), and there is no static C library; the linker flags of
# the build are kept (GNU hash, checked by Yocto)
make -C "$B/multichase.src" ARCH=aarch64 CAP= LDFLAGS="-g -O3 -pthread $LDFLAGS" multichase multiload
# meabo with the flags of its Makefile, for the Cortex-A72; its Makefile would take an ARCH from the environment as the name of another
# Makefile, and it sets LDFLAGS itself (empty without PAPI). -fcommon: validation.h defines an (unused) variable in every
# file that includes it, which GCC 10 and newer reject by default
make -C "$B/meabo.src" CC="$CC" ARCH= LDFLAGS="$LDFLAGS" CFLAGS="$CFLAGS -fopenmp -std=c99 -O3 -ffast-math -funroll-loops -ftree-vectorize \
    -march=armv8-a+fp+simd -mcpu=cortex-a72 -mtune=cortex-a72 -Wall -fmessage-length=0 -frecord-gcc-switches -MMD -fcommon"
cp "$B/tinymembench.src/tinymembench" "$B/multichase.src/multichase" "$B/multichase.src/multiload" "$B/"
cp "$B/meabo.src/meabo.default" "$B/meabo"

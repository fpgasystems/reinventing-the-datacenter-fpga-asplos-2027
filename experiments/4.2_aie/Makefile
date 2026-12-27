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

# The AI Engine GEMM (README.md, Build): one device image per number format, each with the GEMM vFPGA of hw/src and the graph of
# gemm/<format>/aie, which starts with the card. On the host of the card: "make sw", the host programs of the GEMM.
SHELL         := /bin/bash
XILINX        ?= /tools/Xilinx/2025.2
CMAKE         ?= $(shell command -v cmake)
FORMATS       := bf16 i8 i16 i32 fp8
# Hosts older than Ubuntu 22.04: a folder with a libdebuginfod.so.1 for the readelf of aiecompiler 2025.2 (README.md, Notes)
AIE_LIBS      ?=

# Every step has only the 2025.2 tools (Vivado, Vitis) in a clean environment; TERM for Coyote's Tcl
TOOLS         := env -i HOME="$(HOME)" USER="$(USER)" LANG=en_US.UTF-8 TERM=xterm PATH=/usr/local/bin:/usr/bin:/bin \
                   XILINXD_LICENSE_FILE="$(XILINXD_LICENSE_FILE)" $(if $(AIE_LIBS),LD_LIBRARY_PATH="$(AIE_LIBS)") bash -c
ENV_2025      := { source $(XILINX)/Vivado/settings64.sh; source $(XILINX)/Vitis/settings64.sh; } > /dev/null

all: hw

hw: $(foreach f,$(FORMATS),hw/builds/vck5000_$(f)/bitstreams/cyt_top.pdi)
hw/builds/vck5000_%/bitstreams/cyt_top.pdi: | ../4.1_arm/paper_coyote
	$(TOOLS) '$(ENV_2025) && $(CMAKE) -S hw -B hw/builds/vck5000_$* -DGEMM_FORMAT=$* && \
	  $(CMAKE) --build hw/builds/vck5000_$* --target project && $(CMAKE) --build hw/builds/vck5000_$* --target bitgen'

# The Coyote of the experiment (../4.1_arm/scripts/setup_exact_coyote.sh)
../4.1_arm/paper_coyote:
	$(MAKE) -C ../4.1_arm coyote

sw: | ../4.1_arm/paper_coyote
	$(CMAKE) -S sw -B builds/sw && $(CMAKE) --build builds/sw

.PHONY: all hw sw

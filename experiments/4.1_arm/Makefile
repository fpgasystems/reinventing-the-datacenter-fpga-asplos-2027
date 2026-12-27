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

# Linux on the Arm cores of the VCK5000 with the memory benchmarks (README.md, Build): the hardware of hw/ and the Linux image that
# Coyote builds with PetaLinux and adds to the device image, so that Linux boots when the card is programmed.
SHELL         := /bin/bash
XILINX        ?= /tools/Xilinx/2025.2
CMAKE         ?= $(shell command -v cmake)
HW            ?= hw/builds/vck5000

# Every step has only the 2025.2 tools (Vivado, Vitis, PetaLinux) in a clean environment; TERM for Coyote's Tcl
TOOLS         := env -i HOME="$(HOME)" USER="$(USER)" LANG=en_US.UTF-8 TERM=xterm PATH=/usr/local/bin:/usr/bin:/bin \
                   XILINXD_LICENSE_FILE="$(XILINXD_LICENSE_FILE)" bash -c
ENV_2025      := { source $(XILINX)/Vivado/settings64.sh; source $(XILINX)/Vitis/settings64.sh; \
                   source $(XILINX)/petalinux/settings.sh; } > /dev/null

PDI           := $(HW)/bitstreams/cyt_top.pdi

all: hw

# The Coyote of the experiment: d0a12c5d (pull request #332) with coyote_patches/
coyote: paper_coyote
paper_coyote:
	bash scripts/setup_exact_coyote.sh

# The memory benchmarks, at the commits of the paper's runs
fetch:
	$(MAKE) -C arm fetch

# The hardware and the device image with Linux (make bitgen ends with make linux)
hw: $(PDI)
$(PDI): | paper_coyote fetch
	$(TOOLS) '$(ENV_2025) && $(CMAKE) -S hw -B $(HW) && $(CMAKE) --build $(HW) --target project && $(CMAKE) --build $(HW) --target bitgen'

# Only Linux again (e.g., after a change in arm/), into the same device image
linux: | paper_coyote fetch
	$(TOOLS) '$(ENV_2025) && $(CMAKE) --build $(HW) --target linux'

# On the host of the card: the Coyote driver
host: | paper_coyote
	cd paper_coyote/driver && $(MAKE) TARGET_PLATFORM=versal

.PHONY: all coyote fetch hw linux host

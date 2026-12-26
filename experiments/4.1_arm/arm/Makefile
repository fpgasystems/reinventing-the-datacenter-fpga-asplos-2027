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

# Fetches the memory benchmarks into src/, at the commits of the paper's runs; ../hw builds them into the root file system of Linux
# (ARM_APP_DIR: CMakeLists.txt, build.sh). meabo.patch: meabo's validation.h defines a variable, which GCC 10 and newer reject as
# defined twice; the patch makes it a type.
SRC = src/tinymembench src/multichase src/meabo

fetch: $(SRC)

# clone <URL> <commit> <folder>
clone = rm -rf $(3) && git clone -q $(1) $(3) && git -C $(3) checkout -q $(2)

src/tinymembench:
	$(call clone,https://github.com/ssvb/tinymembench.git,a2cf6d7e382e3aea1eb39173174d9fa28cad15f3,$@)
src/multichase:
	$(call clone,https://github.com/google/multichase.git,6e10f1c09eeee8a9dcb8807282eadd9eca39b710,$@)
src/meabo: meabo.patch
	$(call clone,https://github.com/ARM-software/meabo.git,8996427bbcad99e721a4f75fdb53a8a980757c5c,$@)
	git -C $@ apply $(CURDIR)/meabo.patch

clean:
	$(RM) -r src

.PHONY: fetch clean

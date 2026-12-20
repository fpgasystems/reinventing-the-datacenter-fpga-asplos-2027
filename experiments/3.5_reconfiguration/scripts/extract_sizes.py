#!/usr/bin/env python3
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

"""Partial image sizes of the DFX builds (Fig. 5 normalisation, Fig. 7).

    python3 scripts/extract_sizes.py hw/builds > results/sizes.csv

Reads <builds>/build_<device>_<app>_<lut_k>k/bitstreams/config_0/vfpga_c0_0*.{bin,pdi} and prints one CSV row
per image: device, lut_k, app, compressed, size_B. Uncompressed images have the suffix _uncompressed; in the
paper's builds (before Coyote's COMPRESSED_BITSTREAM/UNCOMPRESSED_BITSTREAM options) they were named
vfpga_c0_0_default, and the compressed ones vfpga_c0_0_compressed.
"""

import glob
import os
import re
import sys

print('device,lut_k,app,compressed,size_B')
for path in sorted(glob.glob(os.path.join(sys.argv[1], 'build_*', 'bitstreams', 'config_0', 'vfpga_c0_0*'))):
    m = re.search(r'build_(u55c|v80)_(aes|hll|dist)_(\d+)k/bitstreams/config_0/vfpga_c0_0(_\w+)?\.(bin|pdi)$', path)
    if m:
        device, app, lut_k, suffix = m.group(1, 2, 3, 4)
        print(f'{device},{lut_k},{app},{suffix not in ("_uncompressed", "_default")},{os.path.getsize(path)}')

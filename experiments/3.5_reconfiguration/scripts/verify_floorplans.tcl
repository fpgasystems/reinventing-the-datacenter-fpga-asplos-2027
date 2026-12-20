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

# Counts the LUTs in the vFPGA floorplan (pblock) of routed DFX builds. Prints one line per build: <build>,<LUTs>
#   vivado -mode batch -nojournal -nolog -source scripts/verify_floorplans.tcl \
#       -tclargs hw/builds/build_*_hll_*/checkpoints/config_0/shell_routed_c0.dcp | grep ^build_
# (One app per floorplan is enough: all apps of a device and size share the floorplan.)

foreach dcp $argv {
    open_checkpoint $dcp
    set pb [get_pblocks pblock_inst_user_wrapper_0]
    set build [file tail [file dirname [file dirname [file dirname $dcp]]]]
    puts "$build,[llength [get_bels -of_objects [get_sites -of_objects $pb -filter {SITE_TYPE =~ SLICE*}] -filter {NAME =~ *6LUT}]]"
    close_design
}

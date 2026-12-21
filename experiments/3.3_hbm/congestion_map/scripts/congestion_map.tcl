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

# Fig. 2b: V80 with 28 HBM NMUs (chan_scaling, r4_axi7), from its routed checkpoint
# Usage (Vivado 2025.2, GUI): vivado -mode gui -source congestion_map.tcl -tclargs <build>/checkpoints/shell_routed.dcp
open_checkpoint [lindex $argv 0]

# Left: the shell's HBM infrastructure (design_hbm) in green
highlight_objects -color green [get_cells -hierarchical -filter {NAME =~ inst_shell/inst_int_hbm/*}]

# Right: routing congestion; shown in the Device window with Metric -> "Vertical and Horizontal Routing Congestion per CLB"
report_design_analysis -congestion -file congestion.rpt

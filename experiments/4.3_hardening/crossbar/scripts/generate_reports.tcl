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

# Generates the reports of one routed crossbar build, into <build dir>/reports/:
# utilization_hier.rpt (vFPGA and crossbar totals) and timing_user.rpt (worst setup path of the vFPGA).
#   vivado -mode batch -source scripts/generate_reports.tcl -tclargs <build dir>

set build_dir [lindex $argv 0]

open_checkpoint $build_dir/checkpoints/shell_routed.dcp
report_utilization -hierarchical -hierarchical_depth 12 -file $build_dir/reports/utilization_hier.rpt
set user_wrapper [get_cells -hierarchical -filter {NAME =~ */inst_user_wrapper_0}]
report_timing -setup -max_paths 1 -cells $user_wrapper -file $build_dir/reports/timing_user.rpt

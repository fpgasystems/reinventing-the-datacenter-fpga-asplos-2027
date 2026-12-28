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

# The console of Linux on the Arm cores over JTAG (the DCC, console=hvc0), served on a TCP port for scripts/run_arm.py.
# Usage: xsdb scripts/arm_jtag_console.tcl <file for the port> [<JTAG cable serial of the card>]
# The cable serial selects the card if the host has several. Writes the port to the file, then serves until it is killed.
lassign $argv port_file serial
connect
# Cortex-A72 #0 appears once the device image is loaded
set filter "jtag_cable_serial =~ \"*$serial*\" && name =~ \"Cortex-A72 #0\""
for {set i 0} {[catch {targets -set -filter $filter; jtagterminal -socket} port]} {incr i} {
    if {$i == 120} { puts "ERROR: no JTAG console on the Cortex-A72 #0 of cable $serial: $port"; exit 1 }
    after 1000
}
set f [open $port_file w]; puts $f $port; close $f
puts "PORT $port"
vwait forever

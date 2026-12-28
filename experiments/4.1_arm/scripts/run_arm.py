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
######################################################################################


"""Tables 5-7: runs the memory benchmarks on Linux on the Arm cores of a programmed VCK5000.

    python3 scripts/run_arm.py [--cable <JTAG cable serial>] [--out results]

The console of Linux runs over JTAG. The script starts xsdb (from Vivado, on the PATH) with arm_jtag_console.tcl, which serves
the console of the first Cortex-A72 on a TCP port. It then logs in as root and runs the benchmarks one after the other. The
output of each benchmark is appended to <out>/tinymembench.log, multichase.log (multichase and multiload) or meabo.log, after
a line with the command; scripts/parse_arm.py reads these logs. Takes about 15 minutes.
"""

import argparse
import os
import re
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time

# (log, command); 2 threads/cores = both Cortex-A72 cores
BENCHMARKS = [
    ('tinymembench', 'tinymembench'),
    ('multichase', 'multichase -m 512M -v'),
    ('multichase', 'multiload -n 5 -t 2 -m 512M -l memcpy-libc -v'),
    ('multichase', 'multiload -n 5 -t 2 -m 512M -l memset-libc -v'),
    ('meabo', 'meabo -C 2'),
]
PROMPT = '@@P@@ '
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))

parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
parser.add_argument('--cable', default='', help='serial of the JTAG cable of the card (default: any; needed with several cards)')
parser.add_argument('--out', default=os.path.join(SCRIPT_DIR, '..', 'results'), help='folder of the logs (default: results/)')
parser.add_argument('--login-timeout', type=int, default=300, help='seconds to wait for the login prompt (default: 300)')
parser.add_argument('--timeout', type=int, default=3600, help='seconds per benchmark (default: 3600)')
args = parser.parse_args()


class Console:
    """Login shell on the console that arm_jtag_console.tcl serves on a TCP port."""

    def __init__(self, port):
        self.sock = socket.create_connection(('127.0.0.1', port))
        self.buf = ''

    def send(self, text):
        self.sock.sendall(text.encode())

    def expect(self, pattern, timeout, poke=None):
        # Waits for a regex in the received text; returns (text before it, match) and keeps the rest
        end = time.time() + timeout
        next_poke = time.time() + 5
        rx = re.compile(pattern)
        while True:
            m = rx.search(self.buf)
            if m:
                before, self.buf = self.buf[:m.start()], self.buf[m.end():]
                return before, m
            if time.time() > end:
                raise TimeoutError(f'no "{pattern}" after {timeout} s; last output: {self.buf[-300:]!r}')
            if poke is not None and time.time() > next_poke:
                self.send(poke)
                next_poke = time.time() + 5
            if select.select([self.sock], [], [], 1)[0]:
                data = self.sock.recv(4096)
                if not data:
                    raise ConnectionResetError('the console closed the connection')
                self.buf += data.decode(errors='replace').replace('\r\n', '\n').replace('\r', '')

    def login(self, timeout):
        # Enter repeats the login prompt if it was printed before the connection was open
        # The prompt of this script (PS1 below) if an earlier run was interrupted before it logged out
        _, m = self.expect(r'(login: |Password: |[#$] |' + re.escape(PROMPT) + r')$', timeout, poke='\n')
        if m.group(1) == 'login: ':
            self.send('root\n')
            _, m = self.expect(r'(Password: |[#$] )$', 60)
        if m.group(1) == 'Password: ':
            self.send('root\n')
            self.expect(r'[#$] $', 60)
        # No line wrapping of the echoed commands, and a prompt that the echo of a command does not contain
        self.send("stty cols 4096; export PS1='@@''P@@ '\n")
        self.expect(re.escape(PROMPT) + '$', 60)

    def run(self, cmd, timeout):
        """Runs a command; returns its exit code and output."""
        self.send(cmd + '; echo @@RC=$?@@\n')
        out, m = self.expect(r'@@RC=(\d+)@@\n', timeout)
        self.expect(re.escape(PROMPT) + '$', 60)
        lines = out.split('\n', 1)  # the first line is the echoed command
        return int(m.group(1)), lines[1] if len(lines) > 1 else ''


# The console over JTAG, until the end of this script
tmp = tempfile.mkdtemp()
port_file = os.path.join(tmp, 'port')
con = None
xsdb = subprocess.Popen(['xsdb', os.path.join(SCRIPT_DIR, 'arm_jtag_console.tcl'), port_file] + ([args.cable] if args.cable else []))
try:
    for _ in range(180):
        if os.path.exists(port_file) and os.path.getsize(port_file) or xsdb.poll() is not None:
            break
        time.sleep(1)
    if xsdb.poll() is not None or not os.path.exists(port_file):
        sys.exit('Error: no console over JTAG (see the output of xsdb above)')
    with open(port_file) as f:
        port = int(f.read())

    # The console can drop a connection right after it opened; connect again
    for attempt in range(5):
        try:
            con = Console(port)
            con.login(args.login_timeout)
            break
        except (BrokenPipeError, ConnectionResetError, ConnectionRefusedError):
            if attempt == 4:
                raise
            time.sleep(5)
    _, host = con.run('hostname', 60)
    _, uname = con.run('uname -a', 60)
    print(f'Linux on the Arm cores: {uname.strip()}')

    os.makedirs(args.out, exist_ok=True)
    for log in sorted(set(log for log, _ in BENCHMARKS)):
        open(os.path.join(args.out, f'{log}.log'), 'w').close()
    for log, cmd in BENCHMARKS:
        print(f'Running {cmd}', flush=True)
        rc, out = con.run(cmd, args.timeout)
        with open(os.path.join(args.out, f'{log}.log'), 'a') as f:
            f.write(f'root@{host.strip()}:~# {cmd}\n{out}\n')
        if rc:
            sys.exit(f'Error: "{cmd}" exited with {rc}')
    print(f'Logs in {os.path.relpath(args.out)}/: ' + ', '.join(sorted(set(f'{log}.log' for log, _ in BENCHMARKS))))
finally:
    # Log out, so that the next run finds the login prompt
    if con is not None:
        try:
            con.send('exit\n')
            time.sleep(1)
        except OSError:
            pass
    xsdb.terminate()
    xsdb.wait()
    shutil.rmtree(tmp)

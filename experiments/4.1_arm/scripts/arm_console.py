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

# Runs commands on Linux on the Arm cores of the VCK5000 through its serial console (the PS UART: interface 2 of the card's USB serial
# device on the host of the card). Logs in as root (or uses the shell of an earlier call), runs each command and prints
# "root@<host>:~# <command>", its output and an empty line. Exits with the status of the first command that fails.
import argparse
import os
import re
import select
import sys
import termios
import time
import tty

PROMPT = '@@P@@ '


class Console:
    def __init__(self, path, baud, log):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)
        attr = termios.tcgetattr(self.fd)
        attr[4] = attr[5] = getattr(termios, 'B%d' % baud)
        attr[2] = (attr[2] & ~(termios.CRTSCTS | termios.CSTOPB | termios.PARENB)) | termios.CLOCAL | termios.CREAD | termios.CS8
        termios.tcsetattr(self.fd, termios.TCSANOW, attr)
        self.buf = ''
        self.log = open(log, 'a') if log else None

    def send(self, text):
        os.write(self.fd, text.encode())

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
                raise TimeoutError('no "%s" after %d s; last output: %r' % (pattern, timeout, self.buf[-300:]))
            if poke is not None and time.time() > next_poke:
                self.send(poke)
                next_poke = time.time() + 5
            if not select.select([self.fd], [], [], 1)[0]:
                continue
            text = os.read(self.fd, 4096).decode(errors='replace').replace('\r\n', '\n').replace('\r', '')
            if self.log:
                self.log.write(text)
                self.log.flush()
            self.buf += text

    def login(self, timeout):
        # Enter repeats the login prompt if it was printed before the port was open
        _, m = self.expect(r'(login: |Password: |' + re.escape(PROMPT) + r'|[#$] )$', timeout, poke='\n')
        if m.group(1) == 'login: ':
            self.send('root\n')
            _, m = self.expect(r'(Password: |[#$] )$', 60)
        if m.group(1) == 'Password: ':
            self.send('root\n')
            self.expect(r'[#$] $', 60)
        # No line wrapping of the echoed commands, and a prompt that the echo of this command does not contain
        self.send("stty cols 4096; export PS1='@@''P@@ '\n")
        self.expect(re.escape(PROMPT) + '$', 60)

    def run(self, cmd, timeout):
        self.send(cmd + '; echo @@RC=$?@@\n')
        out, m = self.expect(r'@@RC=(\d+)@@\n', timeout)
        self.expect(re.escape(PROMPT) + '$', 60)
        lines = out.split('\n', 1)  # the first line is the echoed command
        return int(m.group(1)), lines[1] if len(lines) > 1 else ''


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('commands', nargs='+')
    ap.add_argument('--tty', required=True, help='serial port of the Arm cores (/dev/serial/by-id/usb-Xilinx_VCK5000*-if02-port0)')
    ap.add_argument('--baud', type=int, default=115200)
    ap.add_argument('--login-timeout', type=int, default=300, help='seconds to wait for the login prompt (boot)')
    ap.add_argument('--timeout', type=int, default=7200, help='seconds per command')
    ap.add_argument('--log', help='append everything the console prints to this file')
    a = ap.parse_args()
    c = Console(a.tty, a.baud, a.log)
    c.login(a.login_timeout)
    _, host = c.run('hostname', 60)
    for cmd in a.commands:
        rc, out = c.run(cmd, a.timeout)
        sys.stdout.write('root@%s:~# %s\n%s\n' % (host.strip(), cmd, out))
        sys.stdout.flush()
        if rc:
            print('Error: "%s" exited with %d' % (cmd, rc), file=sys.stderr)
            return rc
    return 0


if __name__ == '__main__':
    sys.exit(main())

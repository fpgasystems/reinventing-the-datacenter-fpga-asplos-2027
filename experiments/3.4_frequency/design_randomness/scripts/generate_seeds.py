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


"""Draw N uniform 32-bit RANDOM_VAR values (1 .. 2^32-1; 0 is the baseline)
with a seeded RNG and write them as seeds_<date>.csv (columns: run, random_var).

Usage: generate_seeds.py [-n 10] [--rng-seed <int>] [--out-dir .]
"""

import argparse
import csv
import datetime
import random
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('-n', type=int, default=10, help='number of values (default: 10)')
    parser.add_argument('--rng-seed', type=int, default=2027, help='RNG seed (default: 2027)')
    parser.add_argument('--out-dir', type=Path, default=Path('.'), help='output directory (default: .)')
    args = parser.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    rng = random.Random(args.rng_seed)
    out = args.out_dir / f'seeds_{datetime.date.today():%Y-%m-%d}.csv'
    with open(out, 'w', newline='') as f:
        writer = csv.writer(f)
        writer.writerow(['run', 'random_var'])
        for run in range(1, args.n + 1):
            writer.writerow([run, rng.randint(1, 2**32 - 1)])
    print(out)


if __name__ == '__main__':
    main()

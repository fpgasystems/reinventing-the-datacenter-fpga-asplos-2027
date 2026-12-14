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

"""Unit conventions for Section-3 data.

- Decimal:  KB/MB/GB = 1e3/1e6/1e9 bytes.  Binary: KiB/MiB/GiB = 2^10/2^20/2^30 bytes.
- Plots and tables report throughput in GiB/s and sizes in MiB.
- CSV column names end in their unit: throughput_GiBps, throughput_GBps, size_MiB,
  size_B, latency_us. Throughput units are written <size unit>ps (GBps = GB/s).
- Time units: s, ms, us, ns.
- Convert only through this module; never mix bases within one plot.
"""

SIZE = {
    'B': 1,
    'KB': 10**3, 'MB': 10**6, 'GB': 10**9,
    'KiB': 2**10, 'MiB': 2**20, 'GiB': 2**30,
}
RATE = {f'{u}ps': v for u, v in SIZE.items()}  # bytes per second
TIME = {'s': 10**9, 'ms': 10**6, 'us': 10**3, 'ns': 1}  # nanoseconds


def _table(unit):
    for table in (SIZE, RATE, TIME):
        if unit in table:
            return table
    raise ValueError(f'unknown unit {unit!r}; expected one of {sorted(SIZE) + sorted(RATE) + sorted(TIME)}')


def convert(value, src, dst):
    """Convert a size, a throughput or a time (scalar, numpy array or pandas Series)."""
    s, d = _table(src), _table(dst)
    if s is not d:
        raise ValueError(f'cannot convert {src} to {dst}')
    return value * (s[src] / s[dst])


def unit_of(column):
    """Unit suffix of a CSV column name, e.g. 'throughput_mean_GBps' -> 'GBps'."""
    unit = column.rsplit('_', 1)[-1]
    _table(unit)
    return unit


def column_to(series, dst):
    """Convert a pandas column to dst using the unit in its name."""
    return convert(series, unit_of(series.name), dst)


def gibps(nbytes, seconds):
    """Throughput in GiB/s from a byte count and a duration in seconds."""
    return nbytes / seconds / RATE['GiBps']

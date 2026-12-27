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

"""Tables 5, 6 and 7 of the paper from the ARM benchmark logs, in the layout of the paper.

Reads <dir>/tinymembench_<platform>.log, multichase_<platform>.log (multichase and multiload) and meabo_<platform>.log.
VCK5000 column: the logs of --vck5000: coyote (this artifact, as scripts/run_arm.sh writes them; the default), mc4 or mc1
(opendpu with Linux on 4 or 1 DDR controllers; mc4 is the paper's and the default with --paper). BlueField-2 column: bf2 (Tables 5 and 6) and bf2_x8 (Table 7, all 8 cores),
from results/paper-src/ if <dir> has none. Units and rounding as in the paper: tinymembench MB/s / 1000; multiload, the mean of
its samples in MiB/s, * 2^20 / 10^9; pointer chase, the mean of the samples (multichase itself prints their minimum).

    python3 scripts/parse_arm.py                        # results/ (a run)    -> results/table{5,6,7}.csv
    python3 scripts/parse_arm.py --paper                # results/paper-src/ -> results/paper-src/table{5,6,7}.csv
    python3 scripts/parse_arm.py --paper --vck5000 mc1  # opendpu with Linux on 1 DDR controller in the VCK5000 column
"""

import argparse
import csv
import os
import re

EXP_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PAPER_DIR = os.path.join(EXP_DIR, "results", "paper-src")
PHASES = ["1. FP/int (local)", "2. Vector mul+add", "3. Scalar add/reduce", "4. Vector add", "5. Vector add (indirect)",
          "6. Sparse mat-vec", "7. Linked-list traversal", "8. Electrostatic force", "9. Palindrome", "10. Random access"]


def tinymembench(text):
    return {"copy": float(re.search(r"standard memcpy\s*:\s*([\d.]+) MB/s", text).group(1)),
            "fill": float(re.search(r"standard memset\s*:\s*([\d.]+) MB/s", text).group(1)),
            # The first latency table is without huge pages (MADV_NOHUGEPAGE)
            "random": float(re.search(r"^\s*67108864 :\s*([\d.]+) ns", text, re.M).group(1))}


def multichase(text):
    samples = [float(v) for v in re.findall(r"^\s*[\d.]+\s+avg=([\d.]+)", text, re.M)]
    loads = {}  # load -> (threads, mean MiB/s); the run with the most threads, i.e., all cores
    for avg, values in re.findall(r"LdAvgMibs=([\d.]+).*?\nSamples\s*,[^\n]*\n([^\n]*)", text, re.S):
        cols = [c.strip() for c in values.split(",")]
        load, threads = cols[11], int(cols[6])
        if threads > loads.get(load, (0, 0))[0]:
            loads[load] = (threads, float(avg))
    return {"chase": sum(samples) / len(samples), "loads": loads}


def meabo(text):
    phases = dict((int(p), int(ns) / 1e9) for p, ns in re.findall(r"Phase (\d+) duration \(ns\): (\d+)", text))
    return {"cpus": int(re.search(r"Number of cpus (\d+)", text).group(1)),
            "rows": int(re.search(r"Number of rows (\d+)", text).group(1)),
            "phases": [phases[i] for i in range(1, 11)]}


def read(src, bench, platform):
    for d in (src, PAPER_DIR):
        path = os.path.join(d, f"{bench}_{platform}.log")
        if os.path.exists(path):
            with open(path) as f:
                return path, f.read()
    raise SystemExit(f"Error: no {bench}_{platform}.log in {os.path.relpath(src, EXP_DIR)} or results/paper-src")


def gbps(mibps):
    return mibps * 2**20 / 1e9


def show(title, header, rows, notes):
    w = max(len(r[0]) for r in rows + [header])
    print(f"\n{title}\n  {header[0]:<{w}}  {header[1]:>9}  {header[2]:>11}")
    for r in rows:
        print(f"  {r[0]:<{w}}  {r[1]:>9}  {r[2]:>11}")
    for n in notes:
        print(f"  {n}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--paper", action="store_true", help="the paper's logs in results/paper-src/")
    ap.add_argument("--vck5000", help="logs of the VCK5000 column: coyote (default), mc4 (default with --paper) or mc1")
    args = ap.parse_args()
    src = PAPER_DIR if args.paper else os.path.join(EXP_DIR, "results")
    default = "mc4" if args.paper else "coyote"
    vck = args.vck5000 or default
    suffix = "" if vck == default else "_" + vck
    header = ["", "VCK5000", "BlueField-2"]
    sources, tables = set(), {}

    def logs(bench, vck, bf):
        (p1, t1), (p2, t2) = read(src, bench, vck), read(src, bench, bf)
        sources.update([p1, p2])
        return t1, t2

    v, b = (tinymembench(t) for t in logs("tinymembench", vck, "bf2"))
    tables[5] = ("Table 5. tinymembench single-thread memory bandwidth and latency",
                 [["Copy bandwidth (GB/s)", f"{v['copy'] / 1000:.1f}", f"{b['copy'] / 1000:.1f}"],
                  ["Fill bandwidth (GB/s)", f"{v['fill'] / 1000:.1f}", f"{b['fill'] / 1000:.1f}"],
                  ["Random-read latency (ns)", f"{v['random']:.0f}", f"{b['random']:.0f}"]], [])

    v, b = (multichase(t) for t in logs("multichase", vck, "bf2"))
    cores = f"{v['loads']['memcpy-libc'][0]} threads on the VCK5000, {b['loads']['memcpy-libc'][0]} on the BlueField-2"
    tables[6] = ("Table 6. multichase pointer-chase latency and sustained multiload bandwidth (all cores)",
                 [["Pointer-chase latency (ns)", f"{v['chase']:.0f}", f"{b['chase']:.0f}"],
                  ["Sustained copy bandwidth (GB/s)", f"{gbps(v['loads']['memcpy-libc'][1]):.1f}",
                   f"{gbps(b['loads']['memcpy-libc'][1]):.1f}"],
                  ["Sustained fill bandwidth (GB/s)", f"{gbps(v['loads']['memset-libc'][1]):.1f}",
                   f"{gbps(b['loads']['memset-libc'][1]):.1f}"]], [f"multiload: {cores}"])

    v, b = (meabo(t) for t in logs("meabo", vck, "bf2_x8"))
    rows = [[name, f"{x:.1f}", f"{y:.1f}"] for name, x, y in zip(PHASES, v["phases"], b["phases"])]
    rows.append(["Total", f"{sum(v['phases']):.1f}", f"{sum(b['phases']):.1f}"])
    notes = [f"meabo: {v['cpus']} cores on the VCK5000, {b['cpus']} on the BlueField-2"]
    if v["rows"] != b["rows"]:
        notes.append(f"Phase 6: matrix of {v['rows']} x {v['rows']} on the VCK5000, {b['rows']} x {b['rows']} on the BlueField-2")
    tables[7] = ("Table 7. meabo per-phase runtime (seconds), all cores of each platform", rows, notes)

    print(f"VCK5000: {vck}; logs: " + ", ".join(sorted(os.path.relpath(s, EXP_DIR) for s in sources)))
    for n, (title, rows, notes) in tables.items():
        show(title, header, rows, notes)
        out = os.path.join(src, f"table{n}{suffix}.csv")
        with open(out, "w", newline="") as f:
            csv.writer(f).writerows([header] + rows)
    print(f"\n-> {os.path.relpath(src, EXP_DIR)}/table{{5,6,7}}{suffix}.csv")


if __name__ == "__main__":
    main()

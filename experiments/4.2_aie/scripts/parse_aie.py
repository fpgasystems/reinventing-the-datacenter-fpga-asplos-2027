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

"""Table 8 of the paper (AI Engine vs Jetson Thor), with all GEMM formats, and the details of the AI Engine runs.

Reads results/gemm_coyote.log, as scripts/run_aie.sh writes it, and results/gemm_thor.log (gpu/run_all.sh; from
results/paper-src/ if results/ has none). Throughput = 2 * N^3 operations / time of one GEMM: on the AI Engine the single GEMM of
the host program (first request until the last result is in the card memory), on the Thor one GEMM call (gpu/e2e.h).
Speed-up = AI Engine / Thor, as in the paper.

    python3 scripts/parse_aie.py           # results/ (a run)    -> results/{table8,gemm}.csv
"""

import argparse
import csv
import os
import re

EXP_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PAPER_DIR = os.path.join(EXP_DIR, "results", "paper-src")
# Row order of Table 8; the paper has INT32 (and FP32 pattern matching, which is not part of this artifact)
FORMATS = [("i32", "int32", "INT32", "TOP/s"), ("i16", "int16", "INT16", "TOP/s"), ("i8", "int8", "INT8", "TOP/s"),
           ("bf16", "bf16", "BF16", "TFLOP/s"), ("fp8", "fp8", "FP8", "TFLOP/s")]


def gemm_coyote(text):
    """format -> {n, single: (mean, min, max, rd, wr), b2b: (mean, rd, wr), check}"""
    runs = {}
    for block in re.split(r"^(?=GEMM \w+:)", text, flags=re.M)[1:]:
        fmt, n = re.match(r"GEMM (\w+): \[(\d+) x", block).groups()
        s = re.search(r"^Single GEMM\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+[\d.]+\s+([\d.]+)\s+([\d.]+)", block, re.M)
        b = re.search(r"^\d+ GEMMs back to back\s+([\d.]+)\s+[\d.]+\s+([\d.]+)\s+([\d.]+)", block, re.M)
        runs[fmt] = {"n": int(n), "single": tuple(map(float, s.groups())) if s else None,
                     "b2b": tuple(map(float, b.groups())) if b else None,
                     "check": "PASSED" if re.search(r"^PASSED", block, re.M) else "FAILED"}
    return runs


def gemm_thor(text):
    """format -> (n, ms)"""
    return {fmt.lower(): (int(n), float(ms)) for fmt, n, ms in
            re.findall(r"^(\w+)\s+GEMM (\d+)x\d+x\d+: ([\d.]+) ms end-to-end", text, re.M)}


def read(src, name, fallback=False):
    for d in (src, PAPER_DIR) if fallback else (src,):
        path = os.path.join(d, name)
        if os.path.exists(path):
            with open(path) as f:
                return path, f.read()
    return None, ""


def rate(n, ms):
    return 2 * n**3 / (ms * 1e-3) / 1e12


def show(title, rows, notes=()):
    widths = [max(len(str(r[i])) for r in rows) for i in range(len(rows[0]))]
    print(f"\n{title}")
    for r in rows:
        print("  " + "  ".join(f"{c:<{w}}" if i == 0 else f"{c:>{w}}" for i, (c, w) in enumerate(zip(r, widths))))
    for n in notes:
        print(f"  {n}")


def write(path, rows):
    with open(path, "w", newline="") as f:
        csv.writer(f).writerows(rows)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.parse_args()
    src = os.path.join(EXP_DIR, "results")
    gemm_path, gemm_text = read(src, "gemm_coyote.log")
    thor_path, thor_text = read(src, "gemm_thor.log", fallback=True)
    aie, thor = gemm_coyote(gemm_text), gemm_thor(thor_text)
    print("logs: " + ", ".join(os.path.relpath(p, EXP_DIR) for p in (gemm_path, thor_path) if p))

    # Table 8: one row per GEMM format, in the paper's columns
    table8 = [["Workload", "Thor", "AIE", "Speed-up"]]
    for ours, theirs, label, unit in FORMATS:
        a = rate(aie[ours]["n"], aie[ours]["single"][0]) if aie.get(ours, {}).get("single") else None
        t = rate(*thor[theirs]) if theirs in thor else None
        table8.append([f"Dense GEMM, {label} ({unit})", f"{t:.2f}" if t else "-", f"{a:.2f}" if a else "-",
                       f"{a / t:.2f}x" if a and t else "-"])
    n = next(iter(aie.values()))["n"] if aie else 0
    show(f"Table 8. AI Engine array compared to the NVIDIA Jetson Thor ({n} x {n} x {n})", table8,
         ["The paper's second workload (pattern matching, FP32) is not part of this artifact."])

    # The AI Engine runs in detail
    details = [["Format", "Single [ms]", "min [ms]", "max [ms]", "TOP/s", "Back to back [ms]", "TOP/s", "RD [GB/s]", "WR [GB/s]", "Check"]]
    for ours, _, label, _ in FORMATS:
        r = aie.get(ours)
        if not r or not r["single"] or not r["b2b"]:
            continue
        (mean, lo, hi, _, _), (b2b, rd, wr) = r["single"], r["b2b"]
        details.append([label, f"{mean:.4f}", f"{lo:.4f}", f"{hi:.4f}", f"{rate(r['n'], mean):.2f}", f"{b2b:.4f}",
                        f"{rate(r['n'], b2b):.2f}", f"{rd:.2f}", f"{wr:.2f}", r["check"]])
    show("AI Engine GEMM on Coyote: single GEMMs and GEMMs back to back (card memory traffic of the latter)", details)

    for name, rows in [("table8.csv", table8), ("gemm.csv", details)]:
        write(os.path.join(src, name), rows)
    print(f"\n-> {os.path.relpath(src, EXP_DIR)}/{{table8,gemm}}.csv")


if __name__ == "__main__":
    main()

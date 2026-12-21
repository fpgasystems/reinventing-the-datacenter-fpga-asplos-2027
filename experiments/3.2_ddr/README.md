# 3.2 DDR (Fig. 1b, 4 KiB read latency)

> DRAFT (agent template). The human finalises this file. TODO markers need input.

V80 on-board DDR4 (4 GiB component, `CARD_MEM=ddr`) vs host memory over PCIe (QDMA Gen4x16).

## Vivado version
- Paper: TODO (no build log of the paper's DDR bitstreams was preserved).
- Reproduction: Vivado 2025.2.

## Parts
| Folder | What | Paper item | Origin |
|---|---|---|---|
| `rd_wr/` | FPGA-initiated reads (RD) and writes (WR), 32 transfers per run, 64 B to 4 MiB | Fig. 1b RD, WR bars | Coyote Example 7, modified for `STRM_CARD` + DDR |
| `latency/` | FPGA-initiated single 4 KiB read, FPGA timer | §3.2 text (542.3 ns DDR, 951.2 ns host) | Coyote Example 7, `STRM_CARD` or `STRM_HOST` |
| `loopback/` | host-initiated card loopback DDR => vFPGA (+1) => DDR (R+W) | Fig. 1b DDR R+W bar | Coyote Example 1, card streams 0 (read) and 1 (write) |
| `scripts/plot_ddr.py` | Fig. 1b | | |

The PCIe R+W bar is the V80 Gen4x16 host loopback of `../3.1_pci` (its peak at 4 MiB, in GiB/s); `--pci-csv` overrides the CSV.
The VCK5000 bars of the paper are not part of this artifact (TODO human: deferred).

## Configuration
All bitstreams: V80, `SCLK_F=ACLK_F=400`, `BUILD_OPT=1`, `BUILD_STATIC=1`, `BUILD_SHELL=0`, `EN_SHELL_PBLOCK=0`.
`SCLK_F=400` is inferred: the original benchmark CMake leaves it at the 250 MHz default, but the paper's PCIe RD/WR bars (25.2 GB/s) exceed what a 512-bit static path carries at 250 MHz (16 GB/s).
- `rd_wr/` and `latency/`: `-DTARGET_MEM=ddr` (default; `CARD_MEM=ddr`, `STRM_CARD`) or `-DTARGET_MEM=host` (`STRM_HOST`, no card memory in the shell; the paper's host build probably had DDR in the shell, unused on this path).
- `rd_wr/`: `N_OUTSTANDING=16`; with DDR, `N_CARD_AXI=2` and 4 KiB requests alternate between the two card streams every 32 KiB (transfers ≤ 32 KiB use stream 0 only).
- `latency/`: `N_CARD_AXI=1` (a single 4 KiB read uses one stream).
- `loopback/`: `CARD_MEM=ddr`, `N_OUTSTANDING=16`, `N_CARD_AXI=2`; reads on card stream 0, writes on card stream 1, destination buffer 32 KiB after its allocation.

## Build (Vivado 2025.2, in `screen`)
```bash
source /tools/Xilinx/2025.2/Vivado/settings64.sh
# from rd_wr/hw (latency/hw: the same two builds)
mkdir -p builds/ddr  && cd builds/ddr  && cmake ../.. -DFDEV_NAME=v80 && make project && make bitgen && cd ../..
mkdir -p builds/host && cd builds/host && cmake ../.. -DFDEV_NAME=v80 -DTARGET_MEM=host && make project && make bitgen && cd ../..
# from loopback/hw
mkdir -p builds/ddr  && cd builds/ddr  && cmake ../.. -DFDEV_NAME=v80 && make project && make bitgen
```
TODO human: build time and disk per bitstream.

## Run
Program the bitstream and load the driver (`coyote/util/program_hacc_local.sh`), then from `<part>/sw`:
```bash
mkdir build_sw && cd build_sw && cmake ../ && make
./rd_wr_bench   --mem ddr  --out ../../results    # DDR bitstream  -> results/rd_wr_ddr.csv
./rd_wr_bench   --mem host --out ../../results    # host bitstream -> results/rd_wr_host.csv
./latency_bench --mem ddr  --out ../../results    # -> results/latency_ddr.csv
./latency_bench --mem host --out ../../results    # -> results/latency_host.csv
./loopback_bench           --out ../../results    # -> results/loopback_ddr.csv
```
`--mem` must match the bitstream's `TARGET_MEM` (it is a CSV label). `--clock` (default 400) is the bitstream's `ACLK_F`; the RD/WR and latency benchmarks use it to convert the FPGA cycle count to ns.

## Output
Every row records board, clock, memory and mode.
- `rd_wr_<mem>.csv`, `loopback_ddr.csv`: `board,clock_MHz,mem,mode,size_B,n_transfers,n_runs,time_mean_us,time_std_us,throughput_mean_GiBps,throughput_std_GiBps`, `mode` = `rd`, `wr` or `loopback`. RD/WR time comes from the FPGA timer, loopback time from the host clock (`cBench`).
- `latency_<mem>.csv`: `board,clock_MHz,mem,mode,size_B,n_runs,latency_mean_ns,latency_std_ns`.
- 50 timed runs after 10 warm-up runs; throughput is S/t with S = bytes of one direction in one run (32 transfers).

## Plot
```bash
../../env/bin/python3 scripts/plot_ddr.py --paper   # results/paper-src/*.csv + ../3.1_pci/results/paper-src/results_v80_qdma_g4_x16_f410.csv
../../env/bin/python3 scripts/plot_ddr.py           # results/*.csv + ../3.1_pci/results/pci_v80_gen4_1dev.csv
```
Output: `figures/paper-src/ddr_throughput.{pdf,png}` (`--paper`) or `figures/ddr_throughput.{pdf,png}`. Bars are the peak (maximum over transfer sizes) mean throughput in GiB/s, in the layout of the paper's Fig. 1 (b). `results/paper-src/` holds the paper's peak values (and latencies) in the SW output format, converted to GiB/s from the original log, which printed "MB/s" for values computed as bytes / 2^20 / s (MiB/s); sizes, times and std were not recorded.

## Notes
- The SW waits 100 µs before each run. In `latency/` (Example 7), DONE is set on the completion, not back in idle, so a START right after DONE can be lost; `rd_wr/` sets DONE only back in idle.
- TODO human: before/after numbers of the C5 DDR NoC topology (NMU placement, QoS).
- Unlike the paper's builds, the vFPGAs contain no ILA (debug only).

# 3.2 DDR performance

This directory contains the hardware designs, software and plotting scripts for Fig. 1b of the paper and for the 4 KiB read latency measurement quoted in Section 3.2. The AMD V80 has a single on-board DDR4 memory controller and the VCK5000  has four DDR4 controllers.
This experiment compares the achievable performance of reads and/or writes from DDR relative to PCIe. Following the layout of the other experiments, `hw` contains the hardware design, `sw` is the host run-time to control the hardware and execute the benchmark, and `scripts` parses and plots the results.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Software and driver compilation](#software-and-driver-compilation)

[Deploying and running the benchmark](#deploying-and-running-the-benchmark)

[Parsing and plotting the results](#parsing-and-plotting-the-results)

[Additional information](#additional-information)

## Experiment overview
Fig. 1b shows the peak throughput of reads (RD), writes (WR) and simultaneous reads and writes (R+W) to and from the DDR on the card, next to the same three operations over PCIe. In addition, Section 3.2 reports the latency of a single 4 KiB read from DDR and from host memory. The experiment is split into several small designs, since each measures something different:

| Folder | What it does | Paper item |
|---|---|---|
| `v80/rd_wr` | Reads and writes to the DDR, 32 transfers per run, 64 B to 4 MiB | Fig. 1b, V80 DDR, RD and WR |
| `v80/loopback` | DDR loopback (simultaneous read and write), DDR => vFPGA => DDR | Fig. 1b, V80 DDR, R+W |
| `v80/latency` | FPGA-initiated single 4 KiB read, timed by a counter in the vFPGA, from DDR or from host memory | Section 3.2, 4 KiB read latency |
| `vck5000/card_bench` | Host-initiated reads, writes and R+W to the DDR on 8 card streams, plus a data integrity check | Fig. 1b, VCK5000 DDR |
| Coyote Example 7 | The unmodified FPGA-initiated reads and writes to host memory | Fig. 1b, V80 PCIe, RD and WR |

The PCIe R+W bars are the peak of the host loopback from `../3.1_pci`, so run that experiment first (or use its `results/paper-src/`).

The designs are configured as follows; all parameters are set in the respective `hw/CMakeLists.txt`:

| Design | Board | Clocks (`SCLK_F`/`ACLK_F`) | Card streams (`N_CARD_AXI`) | CMake parameters |
|---|---|---|---|---|
| `v80/rd_wr` | Alveo V80 | 300/300 MHz | 2 | - |
| `v80/loopback` | Alveo V80 | 300/300 MHz | 2 | - |
| `v80/latency` | Alveo V80 | 400/400 MHz | 1 | `-DTARGET_MEM=<ddr\|host>` |
| `vck5000/card_bench` | VCK5000 | default/250 MHz | 8 | `-DFDEV_NAME=vck5000` |
| Coyote Example 7 | Alveo V80 | 400/400 MHz | - | See [Hardware synthesis](#hardware-synthesis) |

In `rd_wr`, a 4 KiB request alternates between the two card streams every 32 KiB; in `loopback`, reads go to card stream 0 and writes to card stream 1. The latency depends on the clock, therefore, `latency` runs at 400 MHz, as in the paper.

## Folder structure
```
3.2_ddr/
├── v80/
│   ├── rd_wr/          # hw/, sw/: RD and WR to DDR (based on Coyote Example 7, modified for card DDR memory)
│   ├── loopback/       # hw/, sw/: R+W in card memory (based on Coyote Example 1, modified for card DDR memory)
│   └── latency/        # hw/, sw/: 4 KiB read latency, TARGET_MEM=<ddr|host>
├── vck5000/card_bench/ # hw/, sw/: DDR benchmark of the VCK5000
├── scripts/plot_ddr.py # Fig. 1b
├── results/            # CSVs of new runs
│   └── paper-src/      # The data behind the paper, as is
└── figures/            # Plots of new runs; figures/paper-src/ for the paper data
```

## Hardware synthesis
All builds follow Coyote's default CMake flow and require Vivado. The paper experiments were done with Vivado 2025.2, though any version between 2024.2 and 2026.1 should work for the V80 and any version between 2022.2 and 2026.1 should work for the VCK5000. Note, however, that different versions may lead to different timing closure. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection. Each part of the benchmark has its own build, where `<3.2_ddr>` is the path to this folder:
```bash
source <path-to-vivado>/settings64.sh

# V80, DDR RD and WR (v80/rd_wr)
cd <3.2_ddr>/v80/rd_wr/hw
mkdir build_hw && cd build_hw
cmake ../
make project && make bitgen

# V80, DDR R+W (v80/loopback)
cd <3.2_ddr>/v80/loopback/hw
mkdir build_hw && cd build_hw
cmake ../
make project && make bitgen

# V80, 4 KiB read latency from DDR (v80/latency)
cd <3.2_ddr>/v80/latency/hw
mkdir build_hw_ddr && cd build_hw_ddr
cmake ../ -DTARGET_MEM=ddr
make project && make bitgen

# V80, 4 KiB read latency from host memory (v80/latency)
cd <3.2_ddr>/v80/latency/hw
mkdir build_hw_host && cd build_hw_host
cmake ../ -DTARGET_MEM=host
make project && make bitgen

# VCK5000, DDR RD, WR and R+W (vck5000/card_bench)
cd <3.2_ddr>/vck5000/card_bench/hw
mkdir build_hw && cd build_hw
cmake ../ -DFDEV_NAME=vck5000
make project && make bitgen

# V80, PCIe RD and WR (Coyote Example 7, as it is)
cd <3.2_ddr>
mkdir build_hw_ex07 && cd build_hw_ex07
cmake ../../../coyote/examples/07_perf_fpga/hw -DFDEV_NAME=v80 -DPCIE_GEN=4 -DSCLK_F=400 -DACLK_F=400 -DN_OUTSTANDING=16 -DBUILD_OPT=1 -DBUILD_STATIC=1 -DBUILD_SHELL=0 -DEN_SHELL_PBLOCK=0
make project && make bitgen
```
The PCIe R+W bars of Fig. 1b are not built here; they come from `../3.1_pci`.

Once complete, the image can be found in `<build folder>/bitstreams/cyt_top.pdi`; the V80 and the VCK5000 are Versal devices, so a programmable device image is generated instead of a bitstream.

## Software and driver compilation
Each design has its own software, built the same way, from the `sw` folder of the design:
```bash
mkdir build_sw && cd build_sw
cmake ../
make
```
The binary is `build_sw/test`. The software of `v80/rd_wr` is also used for the Example 7 bitstream.

**N.B.** The software must be compiled on the node running the experiments. A common error is to compile the software on a build server and run it on a deployment server with an FPGA. This can, however, lead to the software crashing if the CPU or the OS differs between the two (due to illegal instruction exceptions). The same applies if two different nodes hold the V80 and the VCK5000 (as is the case on the HACC).

Both boards are Versal devices, so the driver is compiled with
```bash
make -C coyote/driver TARGET_PLATFORM=versal
```
from the root of the artifact. The module is in `coyote/driver/build/coyote_driver.ko`.

## Deploying and running the benchmark
### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 3.2 can be conducted on the following nodes:
- V80: hacc-gpu-v80-(01|02)
- VCK5000: hacc-gpu-u55c-01 (device 3)

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> [<device>]
```
`<path-to-bitstream>` is the `cyt_top.pdi` of the design from [Hardware synthesis](#hardware-synthesis). `<device>` is the hdev device number of the FPGA (default: 1; for the VCK5000 on the hacc-gpu-u55c-01, use 3). A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```

If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the experiment, as described in [Running the experiment](#running-the-experiment).

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD Alveo V80 and VCK5000, also connected via JTAG to program the FPGA
- A server with PCIe **Gen4 or Gen5**; the VCK5000 is configured in PCIe Gen4x8, and the V80 can be configured in Gen4x16 or Gen5x8 via the CMake parameter PCIE_GEN (both options give the same performance)
- **Linux >= 5**; experiments conducted in the paper used **Linux 6.8 on Ubuntu 22.04 LTS**
- **CMake >= 3.16** and a C++ compiler (e.g., gcc, clang) supporting the **C++17 standard**
- **Vivado**, to build the hardware (described above) and program the FPGA via the Hardware Manager
- **Hugepages enabled**

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from AMI/XRT: `sudo rmmod ami` (V80 with AMI) or `sudo rmmod xocl` and `sudo rmmod xclmgmt` (U55C/VCK5000 with XRT). If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the synthesized bitstream, using the Vivado Hardware Manager via the GUI or a custom script. The image is `<build folder>/bitstreams/cyt_top.pdi`. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

### Running the experiment
From the `build_sw` folder, run the benchmark for the bitstream that is loaded:
```bash
./test --mem ddr  --clock 300 --out <3.2_ddr>/results    # v80/rd_wr, DDR RD and WR
./test --mem host --clock 400 --out <3.2_ddr>/results    # Example 7 bitstream (with the rd_wr software), PCIe RD and WR
./test            --out <3.2_ddr>/results                # v80/loopback, DDR R+W
./test --mem ddr  --clock 400 --out <3.2_ddr>/results    # v80/latency, TARGET_MEM=ddr bitstream
./test --mem host --clock 400 --out <3.2_ddr>/results    # v80/latency, TARGET_MEM=host bitstream
./test            --out <3.2_ddr>/results                # vck5000/card_bench
./test --verify 1                                        # vck5000/card_bench, data integrity of 1 GiB (no CSV)
```
where `<3.2_ddr>` is the path to this folder. The options are:
- `--mem` (`rd_wr` and `latency`, required): `ddr` or `host`. Only a label for the CSV, it has to match the bitstream.
- `--clock` (`rd_wr` and `latency`, default 400): the `ACLK_F` of the bitstream in MHz. The FPGA cycle count is converted to ns with it.
- `--board` (default `v80`; `vck5000` for the VCK5000): label for the CSV.
- `--out` (default `.`): folder of the CSVs.
- `card_bench` has some more: `--min_size` / `--max_size` (4 KiB / 16 MiB), `--bytes` (256 MiB per stream, direction and measurement), `--hugepages` (default true), `--verify <GiB>` (default 0).

In all but `card_bench`, we do 10 warm-up and 50 timed runs. For `rd_wr`, the throughput of a run is S / t, with S the bytes of one direction in that run (32 transfers) and t the time from the counter in the vFPGA.

## Parsing and plotting the results
The benchmarks append their summary to two CSVs in `--out`; the per-size values are only printed to stdout.
- `throughput.csv`: `board, mem, mode, throughput_GiBps`, one row per bar of Fig. 1b. `mode` is `rd`, `wr` or `loopback`, the value is the peak (over the transfer sizes) of the mean throughput. For the VCK5000, `loopback` is (RD + WR) / 2 of a concurrent read and write.
- `latency.csv`: `board, mem, latency_ns`, the mean of 50 single 4 KiB reads.

To plot Fig. 1b, from this folder:
```bash
python3 scripts/plot_ddr.py            # results/throughput.csv and ../3.1_pci/results/pci_<board>_gen4_1dev.csv -> figures/ddr_throughput.{pdf,png}
python3 scripts/plot_ddr.py --paper    # results/paper-src/throughput.csv -> figures/paper-src/ddr_throughput.{pdf,png}
```
If there are several rows for a (board, mem, mode), the latest is used. A board is only drawn if it has rows.

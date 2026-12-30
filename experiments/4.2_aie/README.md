# 4.2 AI Engines (Table 8)

This directory contains the hardware designs, AI Engine graphs, software and scripts for the AI Engine experiment of Section 4.2 of the paper. We measure the throughput of a dense matrix multiplication (GEMM) on the 400 AI Engine cores of the VCK5000 in five number formats, and of a sliding-window pattern matching, and compare them with the GPU of an NVIDIA Jetson Thor. Following the layout of the other experiments, `hw` contains the hardware design, `gemm` the AI Engine graphs, `pm` the graph and hardware design of the pattern matching, `sw` is the host run-time to control the hardware and execute the benchmarks, `gpu` the GPU baselines, and `scripts` parses the results.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Hardware synthesis](#hardware-synthesis)

[Software and driver compilation](#software-and-driver-compilation)

[Deploying and running the benchmark](#deploying-and-running-the-benchmark)

[Parsing the results](#parsing-the-results)

[Additional information](#additional-information)

## Experiment overview
With `EN_AIE`, Coyote connects a vFPGA to the AI Engine array through AXI4 streams, compiles the vFPGA's AI Engine graph with the hardware, and loads it with the device image, so that the graph runs as soon as the card is programmed. In this experiment, the graph computes C = A * B with 1200 x 1200 matrices on all 400 AI Engine cores, organized as 8 chains of 50 cores. The vFPGA feeds the chains from the card memory:
```
host ──offload──> card memory ──8 card streams──> vFPGA (gemm_feed) ──8 streams──> AI Engine, 8 chains of 50 cores
host <──sync───── card memory <──8 card streams── vFPGA (gemm_pack) <──8 streams──┘
```
Chain *i* gets its part of A and B from card stream *i* and returns its part of C on the same stream. Per chain, `gemm_feed` converts the 512-bit card stream to the 128-bit AI Engine stream and `gemm_pack` converts back; `gemm_regs` holds the sizes of the transfers and a cycle counter. The vFPGA does not depend on the number format, so each format only changes the graph:

| Format (`GEMM_FORMAT`) | Graph | Paper item | CMake parameters |
|---|---|---|---|
| `i32` | `gemm/i32/aie` | Table 8, INT32 | `-DFDEV_NAME=vck5000 -DGEMM_FORMAT=i32` |
| `i16` | `gemm/i16/aie` | Table 8, INT16 | `-DFDEV_NAME=vck5000 -DGEMM_FORMAT=i16` |
| `i8` | `gemm/i8/aie` | Table 8, INT8 | `-DFDEV_NAME=vck5000 -DGEMM_FORMAT=i8` |
| `bf16` | `gemm/bf16/aie` | Table 8, BF16 | `-DFDEV_NAME=vck5000 -DGEMM_FORMAT=bf16` |
| `fp8` | `gemm/fp8/aie` | Table 8, FP8 | `-DFDEV_NAME=vck5000 -DGEMM_FORMAT=fp8` |

The host program (`sw/`) generates A and B, computes a reference for C on the CPU in the arithmetic of the AI Engine kernels, and copies the inputs to the card memory. It then runs single GEMMs, each from the first request until the last result is in the card memory, and a batch of GEMMs back to back. Every element of each single result, and of the last result of the batch, is compared with the reference.

On the Jetson Thor, `gpu/int_gemm.cu` runs the INT32 and INT16 GEMMs on the CUDA cores, and `gpu/lt_gemm.cu` runs the BF16, FP8 and INT8 GEMMs on the tensor cores through cuBLASLt, with the fastest kernel configuration whose result passes a sampled check against a reference on the CPU. Both report the end-to-end time of one GEMM call, from the CPU's call until the CPU sees the result, with the inputs in memory and not in the L2 cache (`gpu/e2e.h`). On the Thor, the CPU and the GPU share the memory, so the matrices are in ordinary CPU memory. On a GPU that cannot use CPU memory directly, they are in GPU memory, and no copies between the CPU and the GPU are timed.

The sliding-window pattern matching of `gpu/swpm.cu` computes the sum of squared differences (SSD) between a pattern of 204,800 FP32 values and every position of a 1 GiB FP32 stream, and decides for each position whether it matches, with swpm.cu's certified bound of the FP32 rounding error (a position that the bound does not decide is computed again in FP64). On the AI Engine, it runs on a chain of all 400 cores, each holding 512 values of the pattern in its data memory:
```
host memory ──stream──> vFPGA ──> core 0 ──> core 1 ──> ... ──> core 399 ──8 lanes per position──> vFPGA (pm_pack) ──SSDs──> host memory
```
The stream enters at core 0, and every core forwards the values it no longer needs to the next one, so that all cores work on the same positions. The partial SSD of each position travels from core to core on the cascade, which runs through the rows of the array as a serpentine, and `pm_pack` adds the 8 lanes of the last core into the SSD. The pattern matching has its own device image (`pm/hw`, CMake parameter `-DFDEV_NAME=vck5000`), with the AI Engine at 1.25 GHz (`AIE_F=1250`; the GEMM images keep Coyote's 1 GHz). The host program (`sw/src/pm.cpp`) generates swpm.cu's data, streams it from host memory through the chain, and decides every position as soon as its SSD is in host memory. It checks that the three embedded copies of the pattern are found, that nothing else is, and that the SSDs of the copies and of 4096 evenly spread positions are within the bound of their FP64 value. On the Thor, `gpu/swpm.cu` solves the same problem.

## Folder structure
```
4.2_aie/
├── hw/
│   ├── CMakeLists.txt      # one build per GEMM_FORMAT
│   └── src/                # vFPGA: vfpga_top.svh, hdl/gemm_regs.sv, hls/gemm_feed, hls/gemm_pack
├── gemm/
│   ├── {i32,i16,i8,bf16,fp8}/aie/   # AI Engine graph and kernels of each format
│   └── gemm_layout.h       # matrices <-> streams of the chains (host program)
├── pm/
│   ├── aie/                # pattern matching graph: a chain of all 400 cores (graph.h, pm_tile.cc)
│   ├── hw/                 # its device image: CMakeLists.txt and src/ (vfpga_top.svh, hdl/pm_regs.sv, hls/pm_pack)
│   └── pm_stream.h         # swpm.cu's data, threshold and error bound, and the stream of a run (host program)
├── sw/                     # host programs, one binary per format (gemm_<format>) and one for the pattern matching (pm)
├── gpu/                    # Jetson Thor: int_gemm.cu, lt_gemm.cu, e2e.h, swpm.cu, Makefile, run_all.sh
├── scripts/parse_aie.py    # logs -> CSVs -> Table 8
└── results/                # Logs and CSVs of new runs
    └── paper-src/          # The data behind the paper
```

## Hardware synthesis
The builds require Vivado and Vitis of the same release, since Coyote compiles the graphs with the AI Engine compiler (`aiecompiler`) of Vitis. The paper experiments were done with Vivado and Vitis 2025.2. In general, hardware builds take hours, so it's recommended to use `screen` or `tmux`, to make sure the build survives a lost connection.

There is one build per format, five in total. For the first one, where `<4.2_aie>` is the path to this folder:
```bash
source <path-to-vivado>/settings64.sh
source <path-to-vitis>/settings64.sh
cd <4.2_aie>/hw
mkdir build_hw_i32 && cd build_hw_i32
cmake ../ -DFDEV_NAME=vck5000 -DGEMM_FORMAT=i32
make project && make bitgen
```
For the other formats, only the build folder (`build_hw_<format>`) and `GEMM_FORMAT` change. Once complete, the device image, with the graph, is in `bitstreams/cyt_top.pdi` of the build folder.

The pattern matching is one more build:
```bash
cd <4.2_aie>/pm/hw
mkdir build_hw && cd build_hw
cmake ../ -DFDEV_NAME=vck5000
make project && make bitgen
```

## Software and driver compilation
```bash
cd sw
mkdir build_sw && cd build_sw
cmake ../
make
```
This builds one binary per format, `sw/build_sw/gemm_<format>`, which only works with the device image of the same format. The options of the binaries are `--runs` / `-r` (single GEMMs, default 10), `--batch` / `-b` (GEMMs back to back, default 100) and `--seed` / `-s` (seed of the matrices, default 1). It also builds `sw/build_sw/pm`, for the device image of `pm/hw`, with the options `--runs` / `-r` (passes over the stream, default 1), `--thr` / `-t` (RMSE threshold of a match, default 0.1) and `--values` / `-n` (values of the stream, default 2^28, 1 GiB).

**N.B.** The software must be compiled on the node running the experiments. A common error is to compile the software on a build server and run it on a deployment server with an FPGA. This can, however, lead to the software crashing if the CPU or the OS differs between the two (due to illegal instruction exceptions).

The driver, from the root of the artifact:
```bash
make -C coyote/driver TARGET_PLATFORM=versal
```
The module is in `coyote/driver/build/coyote_driver.ko`.

The GPU benchmarks are compiled on the Jetson Thor by `gpu/run_all.sh` (see below), with CUDA 13.2 (`gpu/Makefile`, `-arch=sm_110` for the Thor's GPU; `NVCC=<path>` if `nvcc` is not on the `PATH`).

## Deploying and running the benchmark
### Deploying on the ETHZ HACC
Unless otherwise noted, the experiments in the paper were conducted on the [AMD-ETHZ Heterogeneous Accelerated Compute Cluster (HACC)](https://systems.ethz.ch/research/data-processing-on-modern-hardware/hacc.html), which hosts nodes with varying FPGAs, including U55C, V80 and VCK5000. The HACC is generally publicly available to researchers who can apply for access through the [AMD University Program on HACCs](https://www.amd-haccs.io/). Resources on how to access the ETH HACC cluster, book nodes and configure experiments can be found in the ETH HACC [documentation](https://github.com/fpgasystems/hacc).

At the time of artifact preparation (December 2026), the experiments described in Section 4.2 can be conducted on the following node:
- VCK5000: hacc-gpu-u55c-01

The systems above are configured with Ubuntu 22.04 running Linux 6.8.0 and hugepages enabled; though the configuration of nodes is subject to change over time. Additionally, all nodes include Vivado, CMake and gcc.

Coyote already includes a helper script, `coyote/util/program_hacc_local.sh`, which programs the FPGA with a bitstream and inserts the driver:
```bash
bash coyote/util/program_hacc_local.sh <path-to-bitstream> <path-to-driver-ko> <device>
```
`<path-to-bitstream>` is the `cyt_top.pdi` of the format to run, and `<device>` is the hdev device number of the VCK5000, which `hdev examine` lists. A successful completion of the FPGA programming and driver insertion can be checked via a call to
```bash
sudo dmesg
```

If the driver insertion and bitstream programming went correctly through, the last printed message should be `probe returning 0`. If you see this, your system is all ready to run the experiment, as described in [Running the experiment](#running-the-experiment).

### Deploying on an independent set-up
Before deploying the experiment on an independent set-up, ensure the following system requirements are met:
- **FPGA**: AMD VCK5000, also connected via JTAG to program the FPGA
- A server with PCIe **Gen4**; the VCK5000 is configured in PCIe Gen4x8
- **Linux >= 5**; experiments conducted in the paper used **Linux 6.8 on Ubuntu 22.04 LTS**
- **CMake >= 3.16** and a C++ compiler (e.g., gcc, clang) supporting the **C++17 standard**, and Boost (`program_options`)
- **Vivado**, to build the hardware (described above) and program the FPGA via the Hardware Manager
- **Hugepages enabled**: the host programs need up to 48 free 2 MiB huge pages (the pattern matching 48, the GEMM up to 40)

The steps to follow when deploying the experiment on an independent set-up are:

0. Remove any stock FPGA drivers from XRT: `sudo rmmod xocl` and `sudo rmmod xclmgmt`. If the FPGA is already running Coyote, remove its driver: `sudo rmmod coyote_driver`.
1. Program the FPGA with the `bitstreams/cyt_top.pdi` of the format to run, using the Vivado Hardware Manager via the GUI or a custom script. An example TCL script to program the bitstream can be found [here](https://github.com/fpgasystems/hdev/blob/main/cli/program/flash_bitstream.tcl).
2. Rescan the PCIe devices (e.g., by removing the FPGA's PCIe device and rescanning the bus via `/sys/bus/pci`); this may require some tuning for your system. Alternatively, you can do a **warm** reboot of the system, which rescans PCIe but keeps the bitstream loaded.
3. Insert the driver using `sudo insmod coyote/driver/build/coyote_driver.ko`.

If the driver insertion and bitstream programming went correctly through, the last printed message in `sudo dmesg` should be `probe returning 0`. If you see this, your system is all ready to run the experiment.

### Running the experiment
Each format has its own device image, so the card is programmed once per format. After programming the card with the image of `<format>`, run its binary from this folder:
```bash
sw/build_sw/gemm_<format> -r 200 -b 10000 > results/gemm_<format>.log
```
That is, 200 single GEMMs and 10000 GEMMs back to back. The run takes less than a minute and ends with `PASSED` if no element of the checked results differs from the reference.

For the pattern matching, after programming the card with `pm/hw/build_hw/bitstreams/cyt_top.pdi`:
```bash
sw/build_sw/pm > results/pm_aie.log
```
The run streams the 1 GiB stream once, takes less than a minute, and ends with `PASSED` if the three embedded copies of the pattern are found, nothing else is, and the checked SSDs are within the bound of their FP64 value.

On the Jetson Thor, from this folder:
```bash
bash gpu/run_all.sh > results/gemm_thor.log
```
The script builds `gpu/int_gemm` and `gpu/lt_gemm` and runs all formats at 1200 x 1200 x 1200. It prints one line per format with the median end-to-end time of one GEMM; with `-v`, it also prints the kernel search and every measurement. The pattern matching on the Thor:
```bash
make -C gpu swpm && gpu/swpm > results/pm_thor.log
```

The GPU benchmarks also run on other NVIDIA GPUs. Set `SM` to the compute capability of the GPU (the default, 110, is the Thor), run `make -C gpu clean` before building for another GPU, and name the GPU when parsing, e.g., on an L4:
```bash
make -C gpu clean
SM=89 bash gpu/run_all.sh > results/gemm_thor.log     # SM=86 on an RTX 3090
python3 scripts/parse_aie.py --device L4
```
The parser always reads the GPU logs as `gemm_thor.log` and `pm_thor.log`; `--device` names the GPU in their CSVs and in the table. FP8 needs tensor cores of compute capability 8.9 or newer; on older GPUs, the FP8 GEMM is skipped. The CUDA libraries (cuBLASLt) must be on the library path, e.g., `LD_LIBRARY_PATH=<cuda>/lib64`.

## Parsing the results
`scripts/parse_aie.py` converts the logs of a run into CSVs and prints Table 8. From this folder (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/parse_aie.py            # results/{gemm,pm}_*.log -> results/{gemm,pm}_{aie,thor}.csv, then Table 8
python3 scripts/parse_aie.py --paper    # Table 8 from results/paper-src/*.csv
```
With `--logs <folder>`, the logs are read from another folder and the CSVs are written there. A device without a CSV there, e.g., the Jetson Thor if only the AI Engine was run, is taken from `results/paper-src/`.

The CSVs are:
- `gemm_aie.csv`: `device, format, m, n, k, chains, mode, gemms, time_mean_ms, time_min_ms, time_max_ms, card_rd_GBps, card_wr_GBps, check`, two rows per format: `single` (mean, minimum and maximum over the single GEMMs) and `back_to_back` (mean time per GEMM of the batch). `card_rd_GBps` and `card_wr_GBps` are the card memory traffic of all chains (GB = 10^9 bytes), and `check` is `PASSED` or `FAILED`.
- `gemm_thor.csv`: `device, format, m, n, k, time_median_ms`, one row per format.
- `pm_aie.csv`: `device, window, values, positions, matches, runs, time_mean_ms, time_min_ms, time_max_ms, check`, the time of the whole stream, from the first request until the SSDs of the last request are in host memory and decided (mean, minimum and maximum over the runs), the matches found, and `check` is `PASSED` or `FAILED`.
- `pm_thor.csv`: `device, window, values, positions, matches, time_ms`, the time of swpm.cu's loop over the stream.

Table 8 shows the throughput, 2 * M * N * K operations divided by the time of one GEMM: on the AI Engine the mean of the single GEMMs, on the Thor the median end-to-end time. For the pattern matching, it is 3 * positions * window FLOP divided by the time of the whole stream, as swpm.cu counts it; without `pm_thor.csv`, the Thor cell of the pattern matching is `-`. The speed-up is AI Engine / Thor.

# 4.2 AI Engines (Table 8)

This directory contains the hardware designs, AI Engine graphs, software and scripts for the AI Engine experiment of Section 4.2 of the paper. We measure the throughput of a dense matrix multiplication (GEMM) on the 400 AI Engine cores of the VCK5000 in five number formats, and compare it with the GPU of an NVIDIA Jetson Thor. Following the layout of the other experiments, `hw` contains the hardware design, `gemm` the AI Engine graphs, `sw` is the host run-time to control the hardware and execute the benchmark, `gpu` the GPU baseline, and `scripts` parses the results.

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

## Folder structure
```
4.2_aie/
├── hw/
│   ├── CMakeLists.txt      # one build per GEMM_FORMAT
│   └── src/                # vFPGA: vfpga_top.svh, hdl/gemm_regs.sv, hls/gemm_feed, hls/gemm_pack
├── gemm/
│   ├── {i32,i16,i8,bf16,fp8}/aie/   # AI Engine graph and kernels of each format
│   └── gemm_layout.h       # matrices <-> streams of the chains (host program)
├── sw/                     # host program, one binary per format (gemm_<format>)
├── gpu/                    # Jetson Thor: int_gemm.cu, lt_gemm.cu, e2e.h, Makefile, run_all.sh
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

## Software and driver compilation
```bash
cd sw
mkdir build_sw && cd build_sw
cmake ../
make
```
This builds one binary per format, `sw/build_sw/gemm_<format>`, which only works with the device image of the same format. The options of the binaries are `--runs` / `-r` (single GEMMs, default 10), `--batch` / `-b` (GEMMs back to back, default 100) and `--seed` / `-s` (seed of the matrices, default 1).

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
- **Hugepages enabled**: the host program needs up to 40 free 2 MiB huge pages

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

On the Jetson Thor, from this folder:
```bash
bash gpu/run_all.sh > results/gemm_thor.log
```
The script builds `gpu/int_gemm` and `gpu/lt_gemm` and runs all formats at 1200 x 1200 x 1200. It prints one line per format with the median end-to-end time of one GEMM; with `-v`, it also prints the kernel search and every measurement.

The GPU benchmarks also run on other NVIDIA GPUs. Set `SM` to the compute capability of the GPU (the default, 110, is the Thor), run `make -C gpu clean` before building for another GPU, and name the GPU when parsing, e.g., on an L4:
```bash
make -C gpu clean
SM=89 bash gpu/run_all.sh > results/gemm_thor.log     # SM=86 on an RTX 3090
python3 scripts/parse_aie.py --device L4
```
The parser always reads the GPU log as `gemm_thor.log`; `--device` names the GPU in `gemm_thor.csv` and in the table. FP8 needs tensor cores of compute capability 8.9 or newer; on older GPUs, the FP8 GEMM is skipped. The CUDA libraries (cuBLASLt) must be on the library path, e.g., `LD_LIBRARY_PATH=<cuda>/lib64`.

## Parsing the results
`scripts/parse_aie.py` converts the logs of a run into CSVs and prints Table 8. From this folder (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 scripts/parse_aie.py            # results/gemm_*.log -> results/gemm_aie.csv, results/gemm_thor.csv, then Table 8
python3 scripts/parse_aie.py --paper    # Table 8 from results/paper-src/*.csv
```
With `--logs <folder>`, the logs are read from another folder and the CSVs are written there. A device without a CSV there, e.g., the Jetson Thor if only the AI Engine was run, is taken from `results/paper-src/`.

The CSVs are:
- `gemm_aie.csv`: `device, format, m, n, k, chains, mode, gemms, time_mean_ms, time_min_ms, time_max_ms, card_rd_GBps, card_wr_GBps, check`, two rows per format: `single` (mean, minimum and maximum over the single GEMMs) and `back_to_back` (mean time per GEMM of the batch). `card_rd_GBps` and `card_wr_GBps` are the card memory traffic of all chains (GB = 10^9 bytes), and `check` is `PASSED` or `FAILED`.
- `gemm_thor.csv`: `device, format, m, n, k, time_median_ms`, one row per format.

Table 8 shows the throughput, 2 * M * N * K operations divided by the time of one GEMM: on the AI Engine the mean of the single GEMMs, on the Thor the median end-to-end time. The speed-up is AI Engine / Thor.

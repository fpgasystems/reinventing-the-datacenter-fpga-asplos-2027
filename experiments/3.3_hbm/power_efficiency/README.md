# 3.3 HBM energy efficiency (Fig. 4)

This directory contains the benchmarks, parsers and plotting scripts for Fig. 4 of the paper. Unlike the other HBM experiments, Fig. 4 doesn't use Coyote and there is no hardware to build. On the FPGAs, we use AMD's xbtest, which comes with its own designs/bitstreams, and on the GPUs, a simple device-to-device copy kernel.

## Table of contents
[Experiment overview](#experiment-overview)

[Folder structure](#folder-structure)

[Set-up](#set-up)

[Running the benchmarks](#running-the-benchmarks)

[Parsing and plotting the results](#parsing-and-plotting-the-results)

[Additional information](#additional-information)

## Experiment overview
Fig. 4 has two parts. Fig. 4a shows how the peak HBM bandwidth of GPUs and FPGAs has evolved over time, reported from vendor numbers listed in `../hbm_evolution/data/hbm_bandwidth.csv`. Nothing is measured for Fig. 4a.

Fig. 4b compares the energy efficiency of HBM (and, for the L4, GDDR6) across the U55C, V80, NVIDIA L4, NVIDIA H100 NVL and AMD MI210. Each device runs a memory stress test that reads and writes at the same time, while we record its power. The energy efficiency is then the bandwidth divided by the power, i.e., GB/s per W or GB/J. The two device types are measured as follows:
- On the FPGAs (U55C, V80), we use the xbtest memory test `simultaneous_wr_rd` for 90 s. The test sequence also includes `only_rd` and `only_wr`. The power is the board power, which xbtest logs once per second.
- On the GPUs (L4, H100 NVL, MI210), we copy a 1 GB buffer from device to device (`cudaMemcpy` / `hipMemcpy`) for 60 s, after a 30 s warm-up. The power is sampled with `nvidia-smi` (L4, H100 NVL) or `rocm-smi --showpower` (MI210) during the copy.

All tools report the bandwidth as reads plus writes, so the numbers can be compared directly. Every device is measured 5 times.

## Folder structure
```
power_efficiency/
├── xbtest/
│   ├── memory_90s.json     # xbtest test sequence
│   └── parse_xbtest.py     # xbtest logs -> CSV
├── gpu/
│   ├── fetch_cuda_samples.sh   # clones cuda-samples v11.8, applies bandwidthTest.patch, builds
│   ├── bandwidthTest.patch     # sustained mode: --duration, --warmup, --size
│   ├── hip_bandwidth_test.cpp  # the same for AMD (HIP)
│   ├── run_nvidia.sh, run_amd.sh
│   └── parse_gpu_runs.py       # GPU logs -> CSV
└── results/                # CSVs of new runs, and the logs of each run
    └── paper-src/          # Logs and CSVs behind the paper, as is
```
The plotting script is `../scripts/plot_power.py`.

## Set-up
xbtest runs on top of the FPGAs' stock shells, so before running it, the FPGAs have to be flashed with their stock image, XRT on the U55C and AVED on the V80, and not with Coyote. If a card was programmed with a Coyote bitstream, re-program it with its stock image first.

**U55C.** We used xbtest 6 with the `xilinx-u55c-gen3x16-xdma-base-3` platform package and XRT, all installed from AMD's `.deb` packages. The packages can be extracted without root with `dpkg -x <package>.deb <xbtest_dir>`. Additionally, xbtest needs `libjson-glib-1.0-0` and `libncurses5` / `libncurses6` on the host. To use the extracted packages, add `<xbtest_dir>/opt/xilinx/xbtest/bin` to `PATH` and `<xbtest_dir>/opt/xilinx/xbtest/lib` to `LD_LIBRARY_PATH`; xbtest then finds the design for the card in the platform package by itself.

**V80.** We used xbtest 7.1.0 with an AVED xbtest design (`amd_v80_gen5x8_25.1_xbtest_stress_20250820`) and the AMI driver 2.4.0. Both have to be installed on the node by an administrator. The design (`.pdi`, `-i` below) and the platform definition (`xbtest_pfm_def.json`, `-e` below) come with the V80 xbtest package; on the node, they can be found with `find / \( -name "*xbtest_stress*.pdi" -o -name "xbtest_pfm_def.json" \) 2>/dev/null`.

**NVIDIA GPUs.** We used `bandwidthTest` from cuda-samples v11.8, extended with a sustained mode by `gpu/bandwidthTest.patch`. `gpu/fetch_cuda_samples.sh` clones cuda-samples, applies the patch and builds it; it needs network access to GitHub. <!-- TODO: exact CUDA toolkit and driver versions of the paper runs -->

**AMD MI210.** We used `gpu/hip_bandwidth_test.cpp`, a HIP version of the same benchmark, with ROCm 6.3.3.

## Running the benchmarks
All commands are run from this folder, five times per device:
```bash
# U55C
for i in 1 2 3 4 5; do
  xbtest -d <bdf> -j xbtest/memory_90s.json -l results/u55c-hbm-sweep-$i
done

# V80
for i in 1 2 3 4 5; do
  xbtest -d <bdf> -j xbtest/memory_90s.json -i <design.pdi> -e <xbtest_pfm_def.json> -l results/v80-hbm-sweep-$i
done

# NVIDIA, SMS=89 for the L4 and 90 for the H100 NVL
bash gpu/fetch_cuda_samples.sh <cuda_samples_dir> 89
for i in 1 2 3 4 5; do
  bash gpu/run_nvidia.sh <cuda_samples_dir>/Samples/1_Utilities/bandwidthTest/bandwidthTest results/l4-dtod-$i
done

# AMD
hipcc gpu/hip_bandwidth_test.cpp -o <build_dir>/hip_bandwidth_test
for i in 1 2 3 4 5; do
  bash gpu/run_amd.sh <build_dir>/hip_bandwidth_test results/amd-dtod-$i <rocm_smi_gpu_id>
done
```
`<bdf>` is the PCIe address of the card (`lspci -d 10ee:` lists the AMD devices; for the U55C, use the device with function 1, e.g., `0000:c4:00.1`) and `<rocm_smi_gpu_id>` is the `rocm-smi` index of the GPU that HIP device 0 runs on. Since `run_nvidia.sh` calls `nvidia-smi` without a GPU index, it should be run on a node with a single NVIDIA GPU. For the two NVIDIA GPUs, name the run folders `l4-dtod-<i>` and `h100-dtod-<i>`, respectively.

## Parsing and plotting the results
The parsers write one CSV per device, with one row per test mode: `device, mode, runs, warmup_s, bw_mean_GBps, bw_std_GBps, power_mean_W, power_std_W, efficiency_mean_GBpJ, efficiency_std_GBpJ`. The efficiency is computed for every run, and the mean and standard deviation are taken over the runs. The first 30 s of every run are not included in the power.
```bash
python3 xbtest/parse_xbtest.py --device U55C --out results/power_u55c.csv results/u55c-hbm-sweep-{1..5}
python3 xbtest/parse_xbtest.py --device V80 --out results/power_v80.csv results/v80-hbm-sweep-{1..5}
python3 gpu/parse_gpu_runs.py --device L4 --out results/power_l4.csv results/l4-dtod-{1..5}
python3 gpu/parse_gpu_runs.py --device H100 --out results/power_h100.csv results/h100-dtod-{1..5}
python3 gpu/parse_gpu_runs.py --device MI210 --out results/power_mi210.csv results/amd-dtod-{1..5}
```
`--device` has to be one of `L4`, `V80`, `U55C`, `MI210` or `H100`. Then, to plot Fig. 4 (the required Python packages are listed in `requirements.txt` at the root of the artifact):
```bash
python3 ../scripts/plot_power.py            # results/power_*.csv -> ../figures/hbm_bw_efficiency.{pdf,png}
python3 ../scripts/plot_power.py --paper    # results/paper-src/power_*.csv -> ../figures/paper-src/hbm_bw_efficiency.{pdf,png}
```
With `--paper`, the script plots the data behind the paper. In both cases, Fig. 4a is read from `../hbm_evolution/data/hbm_bandwidth.csv`.

## Additional information
- Fig. 4 uses GB = 10^9 B, as on its axes, and not GiB like the rest of Section 3.3.
- We use a 1 GB buffer on the GPUs because the L4 has a 48 MB L2 cache, which inflates the bandwidth of small buffers.

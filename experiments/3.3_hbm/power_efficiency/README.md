# 3.3 HBM energy efficiency vs GPUs (Fig. 4)

> DRAFT written by an agent: notes for the human to finalise.

Fig. 4a plots the datasheet peak HBM bandwidth of GPUs and FPGAs over time (`../hbm_evolution/data/hbm_bandwidth.csv`, one row per device with its source URL). Fig. 4b plots energy efficiency (GB/J = GB/s per W) and board power under a bidirectional memory stress test:
- **FPGAs (U55C, V80):** AMD xbtest, HBM test `simultaneous_wr_rd` (also `only_rd`, `only_wr`), 90 s per test. Power is the board power that xbtest logs once per second (U55C column `power_consumption power`, V80 `Total_Power power`).
- **GPUs (L4, H100 NVL, MI210):** sustained device-to-device copy of a 1 GB buffer (`cudaMemcpy`/`hipMemcpy`), 30 s warm-up + 60 s measurement. Power is sampled every 0.1 s with `nvidia-smi --query-gpu=power.draw` (board power; about 7 Hz with the query time) or every 0.5 s with `rocm-smi --showpower` (the GPU's reported package/socket power, not total board power; about 1.6 Hz). TODO (human): confirm the MI210 `rocm-smi` power label.

No Coyote and no FPGA build: xbtest ships its own prebuilt FPGA designs. **Vivado: not used.**

## Tool versions (from the paper's logs)
| Device | Tool | Versions |
|---|---|---|
| U55C | xbtest | xbtest SW 6.0.0, XRT 2.19.194, xbtest platform package `xilinx-u55c-gen3x16-xdma-base-3`, Ubuntu 22.04 (kernel 6.8.0-136) |
| V80 | xbtest | xbtest 7.1.0 (SW build 4064028), AVED `amd_v80_gen5x8_25.1_xbtest_stress_20250820`, AMI driver 2.4.0, AMC 2.4.0, Ubuntu 22.04 (kernel 6.8.0-136) |
| L4, H100 NVL | `bandwidthTest` | cuda-samples v11.8 + `gpu/bandwidthTest.patch`, built with CUDA 13 (the patch disables a `computeMode` check removed in CUDA 13). TODO (human): exact CUDA toolkit and driver versions |
| MI210 | `gpu/hip_bandwidth_test.cpp` | ROCm 6.3.3 (`hipcc`, `rocm-smi`) |

## Hardware and time
One U55C, one V80 (with AVED/AMI installed), and GPU nodes with an L4, an H100 NVL and an MI210 (one NVIDIA GPU per node for `run_nvidia.sh`). One xbtest run takes about 5 min (3 tests × 90 s plus setup; the paper's sessions took 4 min 45 s), so about 25 min per FPGA. One GPU run takes about 1.5 min, so about 8 min per GPU. Disk use is negligible (< 1 MB of logs per device, without the xbtest per-channel CSVs).

## Run
All commands from this folder. Five runs per device. Python packages are in the artifact's `env/`.
```bash
# U55C (xbtest 6): extract the .deb packages (AMD account download) without sudo;
# xbtest needs libjson-glib-1.0-0 and libncurses5/6 on the host and the XRT libraries in the environment
for deb in xbtest-common_*.deb xbtest-sw-6_*.deb xbtest-xilinx-u55c-gen3x16-xdma-base-3_*.deb; do dpkg -x $deb <xbtest_dir>; done
source /opt/xilinx/xrt/setup.sh   # XRT 2.19.194
X=<xbtest_dir>/opt/xilinx/xbtest; P=$X/lib/xilinx-u55c-gen3x16-xdma-base-3
for i in 1 2 3 4 5; do
  $X/6/bin/xbtest -d <bdf> -j xbtest/memory_90s.json -x $P/xclbin/xbtest_stress.xclbin -e $P/xbtest_pfm_def.json -l results/u55c-hbm-sweep-$i
done

# V80 (xbtest 7.1.0 + AVED, installed with sudo by the cluster admin)
A=/opt/amd/aved/amd_v80_gen5x8_25.1_xbtest_stress_20250820
for i in 1 2 3 4 5; do
  xbtest -d <bdf> -j xbtest/memory_90s.json -i $A/design.pdi -e $A/xbtest/metadata/xbtest_pfm_def.json -l results/v80-hbm-sweep-$i
done

# NVIDIA (downloads cuda-samples from GitHub); SMS=89 for the L4, 90 for the H100
bash gpu/fetch_cuda_samples.sh <cuda_samples_dir> 89
for i in 1 2 3 4 5; do bash gpu/run_nvidia.sh <cuda_samples_dir>/Samples/1_Utilities/bandwidthTest/bandwidthTest results/l4-dtod-$i; done

# AMD
hipcc gpu/hip_bandwidth_test.cpp -o <build_dir>/hip_bandwidth_test
for i in 1 2 3 4 5; do bash gpu/run_amd.sh <build_dir>/hip_bandwidth_test results/amd-dtod-$i <rocm_smi_gpu_id>; done

# Parse (one CSV per device) and plot
python3 xbtest/parse_xbtest.py --device U55C --out results/power_u55c.csv results/u55c-hbm-sweep-{1..5}
python3 xbtest/parse_xbtest.py --device V80 --out results/power_v80.csv results/v80-hbm-sweep-{1..5}
python3 gpu/parse_gpu_runs.py --device L4 --out results/power_l4.csv results/l4-dtod-{1..5}
python3 gpu/parse_gpu_runs.py --device H100 --out results/power_h100.csv results/h100-dtod-{1..5}
python3 gpu/parse_gpu_runs.py --device MI210 --out results/power_mi210.csv results/amd-dtod-{1..5}
python3 ../scripts/plot_power.py            # results/power_*.csv -> ../figures/hbm_bw_efficiency.{pdf,png}
python3 ../scripts/plot_power.py --paper    # results/paper-src/power_*.csv -> ../figures/paper-src/hbm_bw_efficiency.{pdf,png}
```
The U55C paper runs used the xbtest package's own `test/memory.json`; it has the same test sequence as `xbtest/memory_90s.json` (only the comments differ). `--device` must be one of `L4`, `V80`, `U55C`, `MI210`, `H100` (the plot's labels and order).

## Output
`power_<device>.csv`, one row per test mode: `device, mode, runs, warmup_s, bw_mean_GBps, bw_std_GBps, power_mean_W, power_std_W, efficiency_mean_GBpJ, efficiency_std_GBpJ`. `mode` is the xbtest test mode or `dtod` (GPU copy). Means and sample standard deviations are over the runs; the efficiency is computed per run.

## Notes
- **Aggregate bandwidth:** all tools count read + write bytes. xbtest reports `average total write+read BW`; the GPU benchmarks count 2 × buffer size per copy.
- **Units:** GB = 10^9 B, as on the paper's axes (GB/s, GB/J); this figure does not use GiB.
- **Power metric:** board power for xbtest (U55C, V80) and `nvidia-smi` (L4, H100); the power reported by `rocm-smi --showpower` for the MI210 (see above).
- **Warm-up:** the first 30 s of each xbtest test (power samples only; xbtest's bandwidth is its own 90 s average) and of each GPU run are dropped.
- **GPU power sampling:** the rates are the loop sleeps plus the query time (the paper runs have about 415–423 post-warm-up samples per NVIDIA run and 94 per MI210 run). `run_nvidia.sh` queries `nvidia-smi` without a GPU index, so run it on a node with one NVIDIA GPU. `run_amd.sh` needs the `rocm-smi` index of the GPU that HIP device 0 runs on (the paper runs sampled `GPU[1]`). TODO (human): how that index was matched to HIP device 0.
- **Paper data:** `results/paper-src/<run>/` holds the parser inputs of the paper's runs (xbtest `memory_HBM_combined_result.csv` and `memory_HBM_power.csv`; GPU `bwtest.log` and `power.csv`), verbatim. `results/paper-src/power_*.csv` are the parser outputs on that data. The L4 run 5 stopped after 47 s of the 60 s window (no `SUMMARY` line); it is included, as in the paper.
- **Known deviations from the paper's Fig. 4b:** all bars are means over the 5 runs. U55C 5.55 GB/J at 69.3 W (paper: 5.65 at 68.0 W); H100 8.87 GB/J at 399.3 W (paper: 8.88 at 399.0 W, which matches run 1 alone). The other bars match (L4 3.21 / 72.0 W, V80 6.33 / 89.6 W, MI210 5.96 / 213.2 W).
- **Fig. 4a:** values and device names as in the paper. The 2021 AMD point (3200 GB/s, `MI200X`) is the MI250X; the 2024 point (6000 GB/s, `MI300X`) matches the MI325X. Agilex M is 820 GB/s as in the figure (819 in the paper's earlier table).
- TODO (human): GPU host details (CPU, OS) and credits.

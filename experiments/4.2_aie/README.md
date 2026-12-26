# 4.2 AI Engines (Table 8)

The AI Engine of the VCK5000 (400 cores) under Coyote (Coyote's AI Engine service, pull request #328). A GEMM of 1200 x 1200 x 1200 in five number formats runs on all 400 cores, fed by a vFPGA from the card memory, and is compared with the GPU of a Jetson Thor. Each format is its own device image: Coyote compiles the graph with the hardware, places it on the AI Engine, and the graph starts when the card is programmed.
```
host ──offload──> card memory ──8 card streams──> vFPGA (gemm_feed) ──8 streams──> AI Engine, 8 chains of 50 cores
host <──sync───── card memory <──8 card streams── vFPGA (gemm_pack) <──8 streams──┘
```

## Vivado version
- Reproduction: Vivado and Vitis 2025.2 (aiecompiler), like the other experiments; the Coyote is `../4.1_arm/paper_coyote` (d0a12c5d with `../4.1_arm/coyote_patches`).

## Parts
| Folder | What | Paper item | Origin |
|---|---|---|---|
| `hw/` | The hardware of one format (`GEMM_FORMAT`): one vFPGA (`src/`) with 8 card streams and 8 AI Engine streams per direction, `gemm_feed` (512 to 128 bits) and `gemm_pack` (128 to 512 bits) per chain, `gemm_regs`; the graph of `../gemm/<format>/aie` | | `gemm_feed`, `gemm_pack`: the feed and pack processes of opendpu's `gemm_io` |
| `gemm/` | GEMM graphs `bf16`, `i8`, `i16`, `i32`, `fp8` as the graph of a Coyote vFPGA (`vfpga_graph` in `gemm/<format>/aie/graph.h`); `gemm_layout.h`: matrices <-> streams of the chains | Table 8 (INT32; the other formats in addition) | opendpu's kernels and placement, with ports instead of PLIOs and the cascade types of 2025.2 |
| `sw/` | Host program, one per format: requests the transfers of the card memory (`invoke`) and compares every element with a reference that the CPU computes in the arithmetic of the kernels | | |
| `gpu/` | GEMM on the GPU of a Jetson Thor (CUDA 13.2, `sm_110`): `int_gemm` (int32, int16 on CUDA cores), `lt_gemm` (bf16, fp8, int8 on tensor cores, cuBLASLt with a search over kernel configurations), `bandwidth` | Table 8 (Thor) | `int_gemm.cu`: kernel of `i32gemm.cu` (openpi-thor/nvfp4-thor) |
| `reproduce.sh` | Build, compile and test in one script | Table 8 | |
| `scripts/run_aie.sh`, `scripts/parse_aie.py` | Runs the GEMMs on the card; logs -> Table 8 (`table8.csv`) and `gemm.csv` | Table 8 | |
| `results/paper-src/` | `gemm_thor.log`: the GEMMs on the Jetson Thor (`gpu/run_all.sh`), the Thor column if a run has no Thor log | Table 8 (Thor) | |

## Configuration
- Hardware (`hw/`): VCK5000 static flow (`BUILD_STATIC=1`, `BUILD_SHELL=0`, `EN_SHELL_PBLOCK=0`), `EN_STRM=1`, `EN_MEM=1`, `N_CARD_AXI=8`, `EN_AIE=1`, `N_AIE_AXI=8`, `N_REGIONS=1`, default clocks (250 MHz). The vFPGA has 8 streams of 128 bits per direction at the shell clock (4 GB/s each): `axis_aie_send[i]` feeds the graph's port `in[i]`, `out[i]` feeds `axis_aie_recv[i]`; Coyote places the PLIOs (AI Engine columns 6 to 13).
- GEMM: chain *i* gets its part of A and B from card stream *i* and returns its part of C on it. The vFPGA only converts between the widths and counts; it does not depend on the number format.
- `run_aie.sh`: 200 single GEMMs and 10000 back to back per format (`-r 200 -b 10000`); every single result and the last of the 10000 are compared with the reference. The host program needs up to 40 huge pages of 2 MiB on the card's NUMA node (24 for bf16); the script reserves 48 for the run and restores the count afterwards.

## Build, compile and test in one script
```bash
./reproduce.sh -j 5                     # build, compile and test on one machine with the tools and the card
./reproduce.sh build -j 5               # on a build machine (about 3 hours; -j: formats built in parallel)
./reproduce.sh compile test             # on the host of the card; ends with "RESULT: ALL OK"
```
`test` takes `-b <PCIe address of the card>`. The stages are the steps below.

## Build (Vivado 2025.2, in `screen`, about 3 hours)
```bash
make -C ../4.1_arm coyote   # the Coyote (../4.1_arm/paper_coyote)
make -j5 hw                 # hw/builds/vck5000_<format>/bitstreams/cyt_top.pdi for bf16, i8, i16, i32 and fp8
```
- The tools are expected in `/tools/Xilinx/2025.2` (`XILINX=<path>` for another place); every step has only the 2025.2 tools in a clean environment.
- On hosts older than Ubuntu 22.04, the `readelf` of aiecompiler 2025.2 needs `libdebuginfod.so.1`: `make hw AIE_LIBS=<folder with one>` (a stub that defines `debuginfod_begin`, `debuginfod_find_debuginfo` and `debuginfod_end` and returns nothing is enough).
- Each build takes about 4 GB. Five builds in parallel need many Vivado synthesis licenses at once (one per IP run); with few licenses, build one format after the other (`make hw`).
- On the host of the card, `make sw` builds the host programs (`builds/sw/gemm_<format>`; needs Boost).

## Run
On the host of the card, from this folder:
```bash
make -C ../4.1_arm host                 # the Coyote driver
make sw
scripts/run_aie.sh                      # about 15 min; ends with "RESULT: ALL OK"
python3 scripts/parse_aie.py            # results/*.log -> Table 8 and the details in results/
```
`run_aie.sh` programs the card with each format's device image (`../4.1_arm/host/program_and_test.sh`; `-b <PCIe address>` if there is more than one card) and runs its host program. One GEMM by hand (other formats: `gemm_i8`, `gemm_i16`, `gemm_i32`, `gemm_fp8`):
```bash
../4.1_arm/host/program_and_test.sh -p hw/builds/vck5000_bf16/bitstreams/cyt_top.pdi -d ../4.1_arm/paper_coyote/driver/build/coyote_driver.ko
sudo builds/sw/gemm_bf16    # expect PASSED
```
Jetson Thor (CUDA 13.2 in `/usr/local/cuda-13.2`): `gpu/run_all.sh > results/gemm_thor.log` builds and runs all formats, one line per format (`-v`: the kernel search and every measurement). Without `results/gemm_thor.log`, `parse_aie.py` takes `results/paper-src/gemm_thor.log`.

## Output: Table 8
`scripts/parse_aie.py` prints Table 8 in the layout of the paper, with a row per GEMM format, and the details of the AI Engine runs:
- `table8.csv`: `Workload,Thor,AIE,Speed-up`. Throughput = 2 * 1200^3 operations / the time of one GEMM: on the AI Engine the single GEMM of the host program (from the first request until the last result is in the card memory, mean over 200), on the Thor one GEMM call (from the CPU's call until it sees the result, inputs not in the L2 cache, `gpu/e2e.h`). Speed-up = AIE / Thor. The Thor log has no int16 and int8 lines.
- `gemm.csv`: per format the single GEMM (mean, min, max over 200 runs) and 10000 GEMMs back to back (mean per GEMM) with their throughput, the card memory traffic of the latter (`RD`, `WR`) and the check (`PASSED`: no element differs from the reference).

## Notes
- The five builds have the same PL; only the graph in the device image differs. They miss timing by 78 ps on one path in the static layer's PCIe block (a reset recovery check inside the CPM4 IP, `XPIPE_GT_OUTCLK_0` to `pluserclk0_bufg_in`); all five run and pass.
- The device images have no locked static design (`../4.1_arm/coyote_patches/0004`): without a shell pblock, the placer mixes static and shell cells in the sites at the Arm boundary of the static layer, and `update_design -black_box` fails. The full image does not need it.
- The graphs keep opendpu's kernels and tile placement. For 2025.2, the cascade ports are `input_cascade<float>` (bf16, int16) and `input_cascade<int32>` (int8, with the same `get_scd_v8int32`/`put_mcd` as before); int32 and fp8 send their results on streams.
- The int16 graph has two column groups and 6 rows per tile (`gemm/i16/aie/config.h`), which its `gemm_fmt.h` does not set; `sw/CMakeLists.txt` passes them to the host program.

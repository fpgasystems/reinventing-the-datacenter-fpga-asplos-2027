# 3.3 HBM (Fig. 2b, Fig. 3a, Fig. 3b, Table 1)

> DRAFT written by an agent: notes for the human to finalise. The power-efficiency parts (Fig. 4, E3b) are not covered here.

All designs target the **V80** (`-DFDEV_NAME=v80`) and build the static layer (`BUILD_STATIC=1`, `BUILD_SHELL=0`, `EN_SHELL_PBLOCK=0`) with `BUILD_OPT=1`. Each `hw/CMakeLists.txt` also sets the `place_design` directive and sub-directives of the paper's build (`PLACE_DIRECTIVE`, `PLACE_SUBDIRECTIVE`); `opt_design`, `phys_opt_design` and `route_design` keep the `BUILD_OPT` directives (`Explore`, `AggressiveExplore`), as in the paper's builds.

**Vivado:** all paper builds used **Vivado 2025.2** (SW Build 6299465, from the builds' Vivado logs); use 2025.2 to reproduce.

| Part | Paper | Design | Clocks (`SCLK/ACLK/HCLK`) | HBM |
|---|---|---|---|---|
| `chan_scaling/` | Fig. 3a, utilisation (§3.3), Fig. 2b | 4 vFPGAs × 7 card streams = 28 NMUs, each sinks its reads; `N_OUTSTANDING=4` | 200/200/400 MHz | block |
| `addr_map_stride/` | Fig. 3b | one vFPGA issues the reads itself (address += stride), on-chip timer; `N_OUTSTANDING=64`, `PMTU_CARD=4096` | 200/200/400 MHz | block, Map A or B |
| `rdwr/hw/rd_wr` | Table 1 RD, WR | Example 7 (FPGA-initiated reads/writes) on `STRM_CARD` | 200/200/400 MHz | block |
| `rdwr/hw/loopback` | Table 1 RD+WR rows | Example 1 `perf_local` card loopback (HBM → vFPGA → HBM, +1 per integer) | 200/200/400 MHz | unified, `EN_MEM_STRIPE=0|1` |
| `congestion_map/` | Fig. 2b | Tcl for the `chan_scaling` routed checkpoint | – | – |

## Build and run
```bash
# Hardware (hours; run in screen), from the part's hw folder, e.g. chan_scaling/hw
mkdir -p builds/v80 && cd builds/v80
cmake ../.. -DFDEV_NAME=v80 && make project && make bitgen
#   addr_map_stride/hw: -DHBM_ADDR_MAP=coyote_block (Map A) or -DHBM_ADDR_MAP=row_bank_column_bgo (Map B), one build each
#   rdwr/hw/loopback:   -DEN_MEM_STRIPE=0 (RD+WR, RD+WR distinct PC) or -DEN_MEM_STRIPE=1 (RD+WR striping), one build each

# Driver and programming (HACC)
make -C <artifact>/coyote/driver TARGET_PLATFORM=versal
bash <artifact>/coyote/util/program_hacc_local.sh bitstreams/cyt_top.pdi <driver.ko>

# Software, from the part's sw folder (rdwr: sw/rd_wr or sw/loopback)
mkdir build_sw && cd build_sw && cmake ../ && make
./hbm_scaling --out ../../results                                  # chan_scaling: 1..28 channels, 32 MiB each
./hbm_bench --map coyote_block --out ../../results                 # addr_map_stride, Map A bitstream (Map B: --map row_bank_column_bgo)
./hbm_rd_wr -o 0 --out ../../../results                            # rdwr RD (-o 1: WR), 64 B to 4 MiB, 32 transfers per run
./hbm_loopback --mode rdwr --out ../../../results                  # EN_MEM_STRIPE=0 bitstream; also --mode rdwr_distinct_pc
./hbm_loopback --mode rdwr_stripe --out ../../../results           # EN_MEM_STRIPE=1 bitstream

# Fig. 3 and Table 1 (Python packages in the artifact's env/), from experiments/3.3_hbm
../../env/bin/python3 -B scripts/plot_hbm.py [--paper]          # figures/hbm_fig3.{pdf,png} (--paper: figures/paper-src/hbm_fig3.{pdf,png})
../../env/bin/python3 -B scripts/table1.py [--paper]
```
`--map` and `--mode` must match the programmed bitstream.

## Output
Every row: `board, hbm_impl, clock_MHz, ..., n_runs, throughput_mean_GiBps, throughput_std_GiBps`; 50 timed runs (10 warm-ups, except `hbm_rd_wr`).
- `hbm_scaling.csv`: `n_regions, n_card_axi, n_channels, size_B`.
- `stride_<map>.csv`: `hbm_addr_map, req_size_B, stride_label, stride_B, n_reps, total_B`.
- `hbm_rd.csv`, `hbm_wr.csv`, `hbm_rdwr*.csv`: `mode, size_B, n_reps`. Table 1 uses the 2 MiB rows of RD and WR (the human's choice; the paper does not record the RD/WR size) and the 32 MiB transfers of RD+WR (`hbm_loopback`), as in the paper.

## Notes
- **Throughput convention:** bytes read (RD, RD+WR) or written (WR) per second, in GiB/s. RD+WR moves the same number of bytes in each direction, so the HBM traffic is twice the value.
- **RD+WR distinct PC:** with one vFPGA and one card stream, `mem_block=0` maps to HBM port 31 (PC 15) and `mem_block=-1` to the first port with free memory (port 0, PC 0). `--mode rdwr_distinct_pc` places the destination there; RD+WR places both buffers in PC 15. The paper run used an unrecorded edit (destination in another block, probably PC 31); PC 15 → PC 0 is kept (human decision): the PCs are still distinct.
- **`hbm_rd_wr` sleep:** Example 7 sets DONE on the last completion, before its FSM is back in IDLE, so a START written right after DONE can be lost. The SW sleeps 100 µs before each run.
- **`N_OUTSTANDING=64`** (`addr_map_stride`) exceeds the `QDMA_N_ACTIVE_QUEUES >= 3 * N_OUTSTANDING` limit of the driver (Coyote known issue BLD-06), which concerns host-stream writes; the benchmark only reads card memory (and offloads the buffer once). It is the paper's setting.
- **`PMTU_CARD=4096`** (`addr_map_stride`): the paper build used 8192 (`PMTU_BYTES`); the CDMA has bugs above 4 KiB and the requests are at most 2 KiB.
- **Timing fallback:** the paper builds met timing after the first `route_design`. The old `CONGESTION_OPT` flow re-routed with `-directive AlternateCLBRouting` when post-route WNS < 0; if a rebuild misses timing, run that re-route by hand on `shell_routed.dcp` (`route_design -unroute`, `route_design -directive AlternateCLBRouting`, `phys_opt_design -directive AggressiveExplore`).
- **Utilisation** (paper build: 18.77 % LUT (paper text: 18.7), 13.29 % REG, 22.24 % BRAM for 28 NMUs): `../../env/bin/python3 -B chan_scaling/scripts/report_util.py chan_scaling/hw/builds/v80/reports/shell_utilization.rpt`.
- **Fig. 2b:** `vivado -mode gui -source congestion_map/scripts/congestion_map.tcl -tclargs chan_scaling/hw/builds/v80/checkpoints/shell_routed.dcp` opens the routed design and highlights the shell's HBM block design (`inst_shell/inst_int_hbm`) in green (left image). For the right image, select in the Device window: Metric → "Vertical and Horizontal Routing Congestion per CLB".
- **Fig. 3a theoretical line:** 12.8 GB/s per NMU, drawn in GiB/s (11.92 GiB/s per NMU); the paper drew 12.8 on the GiB/s axis.
- **Paper data** (`*/results/paper-src/`, verbatim): `results_hbm_scaling.csv` (Fig. 3a; the 1-channel point was measured twice, the later row is used), `results_map_{a,b}.csv` (Fig. 3b; GB/s, Map A = `coyote_block`, Map B = `row_bank_column_bgo`), `results_hbm_concurrent_rw.csv` (Table 1 RD+WR rows; no mode labels: `table1.py` maps the 2026-08-09 rows to the modes by timestamp and skips the older rows, incl. the 4 MiB 19.12 GiB/s runs). No raw data exists for Table 1 RD (11.73) and WR (11.05).
- TODO (human): build time and disk usage per design; credits.

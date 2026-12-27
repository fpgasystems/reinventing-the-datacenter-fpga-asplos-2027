# 4.1 ARM cores (Tables 5, 6, 7)

Linux on the two Cortex-A72 of the VCK5000, next to Coyote (Coyote's Arm cores interface, pull request #332). Memory bandwidth and latency of the ARM (tinymembench, multichase, multiload) and meabo's ten phases of typical kernels, compared with opendpu on the same card (Linux on one or on four DDR controllers), a BlueField-2 and a Xeon Gold 6246R. Coyote builds Linux with the benchmarks in its root file system into the device image: programming the card boots Linux, and a script runs the benchmarks through the card's serial console.

## Vivado version
- Reproduction: Vivado, Vitis and PetaLinux 2025.2, like the other experiments; Coyote builds Linux with the PetaLinux of the Vivado release. The host of the card needs a Vivado hardware manager to program over JTAG (`VIVADO_SETTINGS`, default `/tools/Xilinx/2025.2/Vivado/settings64.sh`), but no license.

## Parts
| Folder | What | Paper item | Origin |
|---|---|---|---|
| `coyote_patches/`, `scripts/setup_exact_coyote.sh` | The Coyote of the experiment in `paper_coyote/`: d0a12c5d (pull request #332, Arm cores of the Versal cards) with six fixes: `0001` and `0002` static and shell synthesis of the Versal builds, `0003` Linux on the VCK5000 (UART console, `clk_ignore_unused`), `0004` the full image although the static design cannot be locked, `0005` the XSA of Linux with its hardware handoff (2025.2), `0006` root on the console (2025.2) | | patches to Coyote |
| `hw/` | The hardware: `EN_ARM` with one vFPGA (Example 17's latency vFPGA, since `EN_ARM` needs a control window) and `BUILD_LINUX`: Linux with the benchmarks in `cyt_top.pdi` | | |
| `arm/` | tinymembench, multichase (with multiload) and meabo, cloned at the commits of the paper's runs (`make fetch`) and built into `/usr/bin` of Linux (`ARM_APP_DIR`: `CMakeLists.txt`, `build.sh`) | Tables 5, 6, 7 | upstream a2cf6d7, 6e10f1c, 8996427 + `meabo.patch` |
| `host/` | `program_and_test.sh`: JTAG programming and the Coyote driver | | |
| `reproduce.sh` | Build, compile and test in one script | Tables 5, 6, 7 | |
| `scripts/run_arm.sh`, `scripts/arm_console.py` | Programs the card and runs the benchmarks through its serial console | | |
| `scripts/parse_arm.py` | Logs -> Tables 5, 6 and 7 (`table5.csv`, `table6.csv`, `table7.csv`) | Tables 5, 6, 7 | |
| `results/paper-src/` | Logs of the paper: `*_mc1` and `*_mc4` (opendpu, Linux on 1 or 4 DDR controllers; the paper's VCK5000 column is `*_mc4`), `*_bf2` (BlueField-2; `meabo_bf2_x8`: 8 cores), `*_6246R` (Xeon Gold 6246R); the tables (`parse_arm.py --paper`) | Tables 5, 6, 7 | |

## Configuration
- Hardware (`hw/`): VCK5000 static flow (`BUILD_STATIC=1`, `BUILD_SHELL=0`, `EN_SHELL_PBLOCK=0`), `N_REGIONS=1`, `EN_STRM=1`, `EN_MEM=1`, `N_CARD_AXI=1`, `EN_ARM=1` (a 4 KiB control window and interrupt line 0 for vFPGA 0), `BUILD_LINUX=1`, default clocks (250 MHz).
- Memory: Linux has 2 GiB, the lower half of DDR controller 0 (at address 0); the card memory is four blocks of 2 GiB, one per controller.
- Console: the PS UART (PMC MIO 16-17), the card's USB serial port, 115200 baud; root logs in without a password. TF-A, U-Boot and Linux use it.
- Benchmarks: the commands of opendpu's logs (`results/paper-src/*_mc1.log`); meabo with `-C 2 -r 8192 -c 8192`, since phase 6's sparse matrix of 16384 x 16384 (1.6 GB) does not fit into 2 GiB. All other sizes are meabo's defaults, as in the other logs.

## Build, compile and test in one script
```bash
./reproduce.sh                          # build, compile and test on one machine with the tools and the card
./reproduce.sh build                    # on a build machine (about 4 hours)
./reproduce.sh compile test             # on the host of the card; ends with "RESULT: ALL OK"
```
`test` takes `-b <PCIe address of the card>` and `-t <serial port of the Arm cores>` (see Run). The stages are the steps below.

## Build (Vivado 2025.2, in `screen`, about 4 hours)
```bash
make coyote    # paper_coyote/ (scripts/setup_exact_coyote.sh)
make fetch     # arm/src/: the benchmarks
make hw        # hw/builds/vck5000/bitstreams/cyt_top.pdi: the hardware and Linux with the benchmarks
```
- The tools are expected in `/tools/Xilinx/2025.2` (`XILINX=<path>` for another place); every step has only the 2025.2 tools in a clean environment.
- `make linux` builds Linux again (e.g., after a change in `arm/`) and puts it into the same device image.
- The first build of Linux downloads packages and takes about 30 minutes of the 4 hours. The build folder takes 31 GB.

## Run
On the host of the card (sudo without a password), from this folder:
```bash
make host                       # the Coyote driver (paper_coyote/driver/build/coyote_driver.ko)
scripts/run_arm.sh              # about 15 min; ends with "RESULT: ALL OK"
python3 scripts/parse_arm.py    # results/*_coyote.log -> Tables 5, 6, 7 in results/
```
`run_arm.sh` programs `cyt_top.pdi` over JTAG (`host/program_and_test.sh`; without `-b`, it finds the card by the device ID of Coyote, `10ee:b03f`, or opendpu, `10ee:b334`). Linux then boots on its own. `scripts/arm_console.py` logs in on the serial console and runs each command. The console is interface 2 of the card's USB serial device, `/dev/serial/by-id/usb-Xilinx_VCK5000*-if02-port0`, which `run_arm.sh` takes if there is one card (else `-t <port>`). By hand: `sudo screen <port> 115200`, login `root`.

## Output: Tables 5, 6 and 7
`scripts/parse_arm.py` prints the tables in the layout of the paper and writes them to `table5.csv`, `table6.csv` and `table7.csv`: VCK5000 from the logs of `--vck5000` (default `coyote`, this artifact; with `--paper`, `mc4`), BlueField-2 from `bf2` (Tables 5 and 6) and `bf2_x8` (Table 7, all 8 cores), taken from `results/paper-src/` if a run has none. Units and rounding as in the paper:
- Table 5: tinymembench `standard memcpy` and `standard memset` (MB/s with 1 MB = 10^6 bytes, / 1000), single random read in 64 MiB without huge pages (ns); one thread.
- Table 6: multichase pointer chase in 512 MiB, the mean of its 5 samples (multichase itself prints their minimum); multiload memcpy and memset, the mean of 5 samples in MiB/s, * 2^20 / 10^9; all cores (2 threads on the VCK5000, 8 on the BlueField-2).
- Table 7: meabo's phases and their sum (s), all cores (2 and 8).

```bash
python3 scripts/parse_arm.py --paper                 # the paper's tables: results/paper-src/ -> results/paper-src/table{5,6,7}.csv
python3 scripts/parse_arm.py --paper --vck5000 mc1   # the same with opendpu on one DDR controller -> table{5,6,7}_mc1.csv
```

## Notes
- `EN_ARM` (pull request #332) gives each vFPGA a control window in the Arm cores' address space and interrupt lines to them, and shares card memory with them (Example 17 of `paper_coyote`); the benchmarks use none of this.
- The device image has no locked static design (`0004`): without a shell pblock, the placer mixes static and shell cells in the sites at the new Arm boundary, and `update_design -black_box` fails. The full image does not need it.

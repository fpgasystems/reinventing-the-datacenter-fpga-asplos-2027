/**
 * This file is part of the Coyote <https://github.com/fpgasystems/Coyote>
 *
 * MIT Licence
 * Copyright (c) 2025-2026, Systems Group, ETH Zurich
 * All rights reserved.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:

 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.

 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

// Includes
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <boost/program_options.hpp>

#include <coyote/cThread.hpp>

// Constants
#define DEFAULT_VFPGA_ID 0

#define N_THROUGHPUT_REPS 32
#define N_RUNS 50
#define N_WARMUPS 10

// Transfer sizes: 64 B to 4 MiB, doubling
#define MIN_SIZE 64
#define MAX_SIZE (4 * 1024 * 1024)

// Registers, corresponding to registers defined the vFPGA
enum class BenchmarkRegisters: uint32_t {
    CTRL_REG = 0,           // AP start, read or write
    DONE_REG = 1,           // Number of completed requests
    TIMER_REG = 2,          // Timer register
    VADDR_REG = 3,          // Buffer virtual address
    LEN_REG = 4,            // Buffer length (size in bytes)
    PID_REG = 5,            // Coyote thread ID
    N_REPS_REG = 6,         // Number of read/write repetitions
    N_BEATS_REG = 7         // Number of expected AXI beats
};

// 01 written to CTRL_REG starts a read operation and 10 written to CTRL registers starts a write
enum class BenchmarkOperation: uint8_t {
    START_RD = 0x1,
    START_WR = 0x2
};

// Returns the FPGA-measured time [ns] of each timed run
std::vector<double> run_bench(
    coyote::cThread &coyote_thread, unsigned int size, int *mem,
    unsigned int transfers, double clock_period_ns, BenchmarkOperation oper
) {
    // Randomly initialise the data
    for (unsigned int i = 0; i < size / sizeof(int); i++) {
        mem[i] = rand() % 1024 - 512;
    }

    // Single iteration of transfers (reads or writes)
    auto benchmark_run = [&]() {
        // Pause between runs (kept from the paper's runs), outside the FPGA-timed window. Needed with the Example 7 bitstream (--mem host):
        // it sets DONE on the completion, not back in ST_IDLE, so a START right after DONE can be lost
        usleep(100);

        // Set the required registers from SW
        uint64_t n_beats = transfers * ((size + 64 - 1) / 64);
        coyote_thread.setCSR(reinterpret_cast<uint64_t>(mem), static_cast<uint32_t>(BenchmarkRegisters::VADDR_REG));
        coyote_thread.setCSR(size, static_cast<uint32_t>(BenchmarkRegisters::LEN_REG));
        coyote_thread.setCSR(coyote_thread.getCtid(), static_cast<uint32_t>(BenchmarkRegisters::PID_REG));
        coyote_thread.setCSR(transfers, static_cast<uint32_t>(BenchmarkRegisters::N_REPS_REG));
        coyote_thread.setCSR(n_beats, static_cast<uint32_t>(BenchmarkRegisters::N_BEATS_REG));

        // Start the operation by writing to the control register
        coyote_thread.setCSR(static_cast<uint64_t>(oper), static_cast<uint32_t>(BenchmarkRegisters::CTRL_REG));

        // Wait until done register is asserted high
        while (!coyote_thread.getCSR(static_cast<uint32_t>(BenchmarkRegisters::DONE_REG))) {}

        // Read from time register and convert to ns
        return (double) coyote_thread.getCSR(static_cast<uint32_t>(BenchmarkRegisters::TIMER_REG)) * clock_period_ns;
    };

    // Run benchmark
    std::vector<double> times;
    for (int j = 0; j < N_WARMUPS; j++) {
        benchmark_run();
    }
    for (int j = 0; j < N_RUNS; j++) {
        times.push_back(benchmark_run());
    }
    return times;
}

std::pair<double, double> mean_std(const std::vector<double> &v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double var = 0.0;
    for (double x : v) var += (x - m) * (x - m);
    return {m, std::sqrt(var / v.size())};
}

int main(int argc, char *argv[]) {
    // CLI arguments
    std::string board, mem_type, out_dir;
    unsigned int clock_mhz;

    boost::program_options::options_description runtime_options("FPGA-initiated read/write throughput (V80 DDR or host memory)");
    runtime_options.add_options()
        ("board", boost::program_options::value<std::string>(&board)->default_value("v80"), "Board of the bitstream (CSV label)")
        ("mem", boost::program_options::value<std::string>(&mem_type)->required(), "Target memory (CSV label): ddr (this experiment's bitstream) or host (unmodified Coyote Example 7 bitstream)")
        ("clock", boost::program_options::value<unsigned int>(&clock_mhz)->default_value(400), "ACLK_F of the bitstream [MHz]; converts the FPGA timer to ns")
        ("out", boost::program_options::value<std::string>(&out_dir)->default_value("."), "Output directory of throughput.csv (rows are appended)");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);
    double clock_period_ns = 1e3 / clock_mhz;

    // Create Coyote thread and allocate memory for the transfer
    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());
    int* mem =  (int *) coyote_thread.getMem({coyote::CoyoteAllocType::HPF, MAX_SIZE});
    if (!mem) {
        std::cerr << "Could not allocate memory; exiting..." << std::endl;
        return EXIT_FAILURE;
    }

    // One row per mode: the peak (over the transfer sizes) of the mean throughput
    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/throughput.csv";
    bool new_csv = !std::filesystem::exists(csv_path);
    std::ofstream csv(csv_path, std::ios::app);
    if (new_csv) {
        csv << "board,mem,mode,throughput_GiBps\n";
    }

    // Benchmark sweep
    for (BenchmarkOperation oper : {BenchmarkOperation::START_RD, BenchmarkOperation::START_WR}) {
        const char *mode = oper == BenchmarkOperation::START_RD ? "rd" : "wr";
        double peak = 0.0;
        for (unsigned int size = MIN_SIZE; size <= MAX_SIZE; size *= 2) {
            // Throughput S/t: S = bytes read or written in one timed run
            std::vector<double> gibps;
            for (double t_ns : run_bench(coyote_thread, size, mem, N_THROUGHPUT_REPS, clock_period_ns, oper)) {
                gibps.push_back((double) N_THROUGHPUT_REPS * size / (t_ns / 1e9) / (1 << 30));
            }
            auto [bw_mean, bw_std] = mean_std(gibps);
            peak = std::max(peak, bw_mean);
            std::cout << mode << ", size = " << size << " B: " << bw_mean << " +/- " << bw_std << " GiB/s" << std::endl;
        }
        csv << board << "," << mem_type << "," << mode << "," << peak << "\n";
    }

    std::cout << "Results written to " << csv_path << std::endl;
    return EXIT_SUCCESS;
}

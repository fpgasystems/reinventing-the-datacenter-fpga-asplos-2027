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
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <boost/program_options.hpp>

#include <coyote/cThread.hpp>

// Constants
#define DEFAULT_VFPGA_ID 0

// Each measurement is a single 4 KiB read
#define SIZE 4096
#define N_LATENCY_REPS 1
#define N_RUNS 50
#define N_WARMUPS 10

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

// 01 written to CTRL_REG starts a read operation
enum class BenchmarkOperation: uint8_t {
    START_RD = 0x1
};

int main(int argc, char *argv[]) {
    // CLI arguments
    std::string board, mem_type, out_dir;
    unsigned int clock_mhz;

    boost::program_options::options_description runtime_options("FPGA-initiated 4 KiB read latency (DDR or host memory)");
    runtime_options.add_options()
        ("board", boost::program_options::value<std::string>(&board)->default_value("v80"), "Board of the bitstream (CSV label)")
        ("mem", boost::program_options::value<std::string>(&mem_type)->required(), "Target memory of the bitstream (TARGET_MEM): ddr or host (CSV label)")
        ("clock", boost::program_options::value<unsigned int>(&clock_mhz)->default_value(400), "ACLK_F of the bitstream [MHz]; converts the FPGA timer to ns")
        ("out", boost::program_options::value<std::string>(&out_dir)->default_value("."), "Output directory of latency.csv (rows are appended)");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);
    double clock_period_ns = 1e3 / clock_mhz;

    // Create Coyote thread and allocate memory for the transfer
    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());
    void *mem = coyote_thread.getMem({coyote::CoyoteAllocType::HPF, SIZE});
    if (!mem) {
        std::cerr << "Could not allocate memory; exiting..." << std::endl;
        return EXIT_FAILURE;
    }

    // Single read of SIZE bytes, timed on the FPGA
    auto benchmark_run = [&]() {
        // DONE is set on the completion, not back in ST_IDLE, so a START right after DONE can be lost
        usleep(100);

        // Set the required registers from SW
        uint64_t n_beats = N_LATENCY_REPS * ((SIZE + 64 - 1) / 64);
        coyote_thread.setCSR(reinterpret_cast<uint64_t>(mem), static_cast<uint32_t>(BenchmarkRegisters::VADDR_REG));
        coyote_thread.setCSR(SIZE, static_cast<uint32_t>(BenchmarkRegisters::LEN_REG));
        coyote_thread.setCSR(coyote_thread.getCtid(), static_cast<uint32_t>(BenchmarkRegisters::PID_REG));
        coyote_thread.setCSR(N_LATENCY_REPS, static_cast<uint32_t>(BenchmarkRegisters::N_REPS_REG));
        coyote_thread.setCSR(n_beats, static_cast<uint32_t>(BenchmarkRegisters::N_BEATS_REG));

        // Start the operation by writing to the control register
        coyote_thread.setCSR(static_cast<uint64_t>(BenchmarkOperation::START_RD), static_cast<uint32_t>(BenchmarkRegisters::CTRL_REG));

        // Wait until done register is asserted high
        while (!coyote_thread.getCSR(static_cast<uint32_t>(BenchmarkRegisters::DONE_REG))) {}

        // Read from time register and convert to ns
        return (double) coyote_thread.getCSR(static_cast<uint32_t>(BenchmarkRegisters::TIMER_REG)) * clock_period_ns;
    };

    // Run benchmark
    std::vector<double> lat_ns;
    for (int j = 0; j < N_WARMUPS; j++) {
        benchmark_run();
    }
    for (int j = 0; j < N_RUNS; j++) {
        lat_ns.push_back(benchmark_run());
    }
    double lat_mean = std::accumulate(lat_ns.begin(), lat_ns.end(), 0.0) / N_RUNS;
    double var = 0.0;
    for (double x : lat_ns) var += (x - lat_mean) * (x - lat_mean);
    double lat_std = std::sqrt(var / N_RUNS);

    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/latency.csv";
    bool new_csv = !std::filesystem::exists(csv_path);
    std::ofstream csv(csv_path, std::ios::app);
    if (new_csv) {
        csv << "board,mem,latency_ns\n";
    }
    csv << board << "," << mem_type << "," << lat_mean << "\n";

    std::cout << "4 KiB read latency (" << mem_type << "): " << lat_mean << " +/- " << lat_std << " ns" << std::endl;
    std::cout << "Results written to " << csv_path << std::endl;
    return EXIT_SUCCESS;
}

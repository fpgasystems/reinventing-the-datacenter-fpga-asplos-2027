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
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <unistd.h>
#include <boost/program_options.hpp>

#include <coyote/cThread.hpp>

// Constants
#define DEFAULT_VFPGA_ID 0
#define N_THROUGHPUT_REPS 32

// Configuration of the hardware (hw/rd_wr/CMakeLists.txt); the vFPGA timer runs on ACLK
#define ACLK_MHZ 200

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

static std::pair<double, double> mean_std(const std::vector<double>& v) {
    double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = 0.0;
    for (double x : v) sq += (x - m) * (x - m);
    return {m, std::sqrt(sq / v.size())};
}

// Note, how the Coyote thread is passed by reference; to avoid creating a copy of 
// the thread object which can lead to undefined behaviour and bugs. 
// Returns the time of each run in ns
std::vector<double> run_bench(
    coyote::cThread &coyote_thread, unsigned int size, int *mem, 
    unsigned int transfers, unsigned int n_runs, BenchmarkOperation oper
) {
    // Randomly initialise the data
    for (int i = 0; i < size / sizeof(int); i++) {
        mem[i] = rand() % 1024 - 512;     
    }

    // Single iteration of transfers (reads or writes)
    auto benchmark_run = [&]() {
        // The vFPGA sets DONE on the last completion, before its FSM is back in IDLE; a START written too early would be lost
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
        return (double) coyote_thread.getCSR(static_cast<uint32_t>(BenchmarkRegisters::TIMER_REG)) * (1000.0 / ACLK_MHZ);
    };

    // Run benchmark
    std::vector<double> times;
    for(int j = 0; j < n_runs; j++) {
        times.push_back(benchmark_run());
    }
    return times;
}

int main(int argc, char *argv[]) {
    // CLI arguments
    bool operation;
    unsigned int n_runs, min_size, max_size;
    std::string out_dir;

    boost::program_options::options_description runtime_options("Coyote Perf FPGA Options");
    runtime_options.add_options()
        ("operation,o", boost::program_options::value<bool>(&operation)->default_value(false), "Benchmark operation: READ(0) or WRITE(1)")
        ("runs,r", boost::program_options::value<unsigned int>(&n_runs)->default_value(50), "Number of times to repeat the test")
        ("min_size,x", boost::program_options::value<unsigned int>(&min_size)->default_value(64), "Starting (minimum) transfer size")
        ("max_size,X", boost::program_options::value<unsigned int>(&max_size)->default_value(4 * 1024 * 1024), "Ending (maximum) transfer size")
        ("out", boost::program_options::value<std::string>(&out_dir)->default_value("."), "Output directory of the CSV");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);
    BenchmarkOperation oper = operation ? BenchmarkOperation::START_WR : BenchmarkOperation::START_RD;
    std::string mode = operation ? "wr" : "rd";

    HEADER("CLI PARAMETERS:");
    std::cout << "Benchmark operation: " << (operation ? "WRITE" : "READ") << std::endl;
    std::cout << "Number of test runs: " << n_runs << std::endl;
    std::cout << "Starting transfer size: " << min_size << std::endl;
    std::cout << "Ending transfer size: " << max_size << std::endl << std::endl;

    // Create Coyote thread and allocate memory for the transfer, in HBM block 0 (required by block HBM)
    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());
    int* mem =  (int *) coyote_thread.getMem({.alloc = coyote::CoyoteAllocType::HPF, .size = max_size, .mem_block = 0});
    if (!mem) { 
        std::cerr << "Could not allocate memory; exiting..." << std::endl;
        return EXIT_FAILURE;
    }
    coyote_thread.invoke(coyote::CoyoteOper::LOCAL_OFFLOAD, coyote::syncSg{.addr = mem, .len = max_size});

    std::filesystem::create_directories(out_dir);
    std::string csv_path = out_dir + "/hbm_" + mode + ".csv";
    std::ofstream csv(csv_path);
    if (!csv) throw std::runtime_error("Cannot open " + csv_path);
    csv << "board,hbm_impl,clock_MHz,mode,size_B,n_reps,n_runs,throughput_mean_GiBps,throughput_std_GiBps\n";

    // Benchmark sweep
    HEADER("PERF FPGA");
    unsigned int curr_size = min_size;
    while(curr_size <= max_size) {
        // Run throughput test
        std::vector<double> tput_gib;
        for (double t_ns : run_bench(coyote_thread, curr_size, mem, N_THROUGHPUT_REPS, n_runs, oper))
            tput_gib.push_back((double) N_THROUGHPUT_REPS * curr_size / (t_ns * 1e-9) / (1 << 30));
        auto [tput_mean, tput_std] = mean_std(tput_gib);

        csv << "v80,block," << ACLK_MHZ << "," << mode << "," << curr_size << "," << N_THROUGHPUT_REPS << "," << n_runs << ","
            << tput_mean << "," << tput_std << "\n";
        std::cout << "Size: " << std::setw(8) << curr_size << "; Average throughput: " << tput_mean << " +/- " << tput_std << " GiB/s" << std::endl;

        // Update size and proceed to next iteration
        curr_size *= 2;
    }
    std::cout << "Results written to " << csv_path << std::endl;
    return EXIT_SUCCESS;
}

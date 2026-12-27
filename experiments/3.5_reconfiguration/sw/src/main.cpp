/**
 * This file is part of Coyote <https://github.com/fpgasystems/Coyote>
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
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#include <boost/program_options.hpp>

#include <coyote/cRcnfg.hpp>
#include <coyote/cThread.hpp>

#include "reference.hpp"

namespace po = boost::program_options;

// Relative tolerance of the float results (hll, dist): the hardware's float operators may round differently
#define REL_TOL 1e-5f

// aes: encrypt 1 KiB on each of the 3 instances (N_STRM_AXI = 3; instance i: stream i in, stream i out)
static bool test_aes(coyote::cThread &cthread) {
    const uint32_t size = 1024;
    uint8_t *src = (uint8_t *) cthread.getMem({coyote::CoyoteAllocType::HPF, size});
    uint8_t *dst = (uint8_t *) cthread.getMem({coyote::CoyoteAllocType::HPF, size});
    std::vector<uint8_t> ref(size);

    bool pass = true;
    for (uint32_t i = 0; i < 3; i++) {
        for (uint32_t k = 0; k < size; k++) src[k] = k * 7 + i;
        memset(dst, 0, size);

        coyote::localSg src_sg = {.addr = src, .len = size, .dest = i};
        coyote::localSg dst_sg = {.addr = dst, .len = size, .dest = i};
        cthread.clearCompleted();
        cthread.invoke(coyote::CoyoteOper::LOCAL_TRANSFER, src_sg, dst_sg);
        while (cthread.checkCompleted(coyote::CoyoteOper::LOCAL_TRANSFER) != 1) {}

        aes_ref(src, ref.data(), size);
        if (memcmp(dst, ref.data(), size) != 0) {
            std::cout << "aes instance " << i << ": output differs from the reference" << std::endl;
            pass = false;
        }
    }
    return pass;
}

// hll: sketch the words 0, 1, ..., 1023 (1 instance, stream 0). divide_data() (hllsketch_16x32.hpp) also counts the
// previous sketch's last beat (zeros after configuration), so the input holds 0 and ends with the same beat every run.
static bool test_hll(coyote::cThread &cthread) {
    const uint32_t n = 1024;
    uint32_t *items = (uint32_t *) cthread.getMem({coyote::CoyoteAllocType::HPF, n * sizeof(uint32_t)});
    float *estimate = (float *) cthread.getMem({coyote::CoyoteAllocType::HPF, sizeof(float)});
    for (uint32_t k = 0; k < n; k++) items[k] = k;
    estimate[0] = 0;

    coyote::localSg items_sg = {.addr = items, .len = n * sizeof(uint32_t), .dest = 0};
    coyote::localSg estimate_sg = {.addr = estimate, .len = sizeof(float), .dest = 0};
    cthread.clearCompleted();
    cthread.invoke(coyote::CoyoteOper::LOCAL_READ,  items_sg);
    cthread.invoke(coyote::CoyoteOper::LOCAL_WRITE, estimate_sg);
    while (cthread.checkCompleted(coyote::CoyoteOper::LOCAL_WRITE) != 1 || cthread.checkCompleted(coyote::CoyoteOper::LOCAL_READ) != 1) {}

    float ref = hll_ref(items, n);
    std::cout << "hll estimate: FPGA " << estimate[0] << ", reference " << ref << std::endl;
    return std::fabs(estimate[0] - ref) <= REL_TOL * std::fabs(ref);
}

// dist: Euclidean distance and cosine similarity of two vectors of 1024 floats on each of the 2 instances
// (N_STRM_AXI = 5; instance i: vectors on streams 2i and 2i + 1, distance on stream 2i, similarity on stream 2i + 1)
static bool test_dist(coyote::cThread &cthread) {
    const uint32_t n = 1024;
    float *a = (float *) cthread.getMem({coyote::CoyoteAllocType::HPF, n * sizeof(float)});
    float *b = (float *) cthread.getMem({coyote::CoyoteAllocType::HPF, n * sizeof(float)});
    float *distance = (float *) cthread.getMem({coyote::CoyoteAllocType::HPF, sizeof(float)});
    float *similarity = (float *) cthread.getMem({coyote::CoyoteAllocType::HPF, sizeof(float)});
    for (uint32_t k = 0; k < n; k++) {
        a[k] = k % 7;
        b[k] = k % 5;
    }
    std::pair<float, float> ref = dist_ref(a, b, n);

    bool pass = true;
    for (uint32_t i = 0; i < 2; i++) {
        distance[0] = similarity[0] = 0;

        coyote::localSg a_sg = {.addr = a, .len = n * sizeof(float), .dest = 2 * i};
        coyote::localSg b_sg = {.addr = b, .len = n * sizeof(float), .dest = 2 * i + 1};
        coyote::localSg distance_sg = {.addr = distance, .len = sizeof(float), .dest = 2 * i};
        coyote::localSg similarity_sg = {.addr = similarity, .len = sizeof(float), .dest = 2 * i + 1};
        cthread.clearCompleted();
        cthread.invoke(coyote::CoyoteOper::LOCAL_READ,  a_sg);
        cthread.invoke(coyote::CoyoteOper::LOCAL_READ,  b_sg);
        cthread.invoke(coyote::CoyoteOper::LOCAL_WRITE, distance_sg);
        cthread.invoke(coyote::CoyoteOper::LOCAL_WRITE, similarity_sg);
        while (cthread.checkCompleted(coyote::CoyoteOper::LOCAL_WRITE) != 2 || cthread.checkCompleted(coyote::CoyoteOper::LOCAL_READ) != 2) {}

        std::cout << "dist instance " << i << ": distance FPGA " << distance[0] << ", reference " << ref.first
                  << "; similarity FPGA " << similarity[0] << ", reference " << ref.second << std::endl;
        pass &= std::fabs(distance[0] - ref.first) <= REL_TOL * std::fabs(ref.first) &&
                std::fabs(similarity[0] - ref.second) <= REL_TOL * std::fabs(ref.second);
    }
    return pass;
}

// Loads a partial bitstream into vFPGA 0, --iters times, and after each reconfiguration checks the loaded app against
// a software reference (reference.hpp). The Coyote driver logs the time of each reconfiguration to the kernel log;
// scripts/run_reconfig_bench.py runs this binary and reads it from there. Exits with EXIT_FAILURE if a check fails.
int main(int argc, char* argv[]) {
    std::string bitstream_path, app;
    int iters;

    po::options_description opts("DFX Reconfiguration Benchmark Options");
    opts.add_options()
        ("bitstream,b", po::value<std::string>(&bitstream_path)->required(), "Path to partial bitstream (.bin on the U55C, .pdi on the V80)")
        ("app,a",       po::value<std::string>(&app)->required(),            "App in the bitstream: aes, hll or dist (checked after each reconfiguration)")
        ("iters,i",     po::value<int>(&iters)->default_value(5),            "Number of repetitions");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, opts), vm);
    po::notify(vm);
    if (app != "aes" && app != "hll" && app != "dist") {
        std::cerr << "Unknown app: " << app << std::endl;
        return EXIT_FAILURE;
    }

    coyote::cRcnfg rcnfg(0);
    for (int i = 0; i < iters; ++i) {
        rcnfg.reconfigureApp(bitstream_path, 0);

        // Functional check, after the reconfiguration (the driver has already logged its time)
        bool pass;
        {
            coyote::cThread cthread(0, getpid());
            if (app == "aes") pass = test_aes(cthread);
            else if (app == "hll") pass = test_hll(cthread);
            else pass = test_dist(cthread);
        }
        std::cout << "Reconfiguration " << i << ": " << app << (pass ? " PASS" : " FAIL") << std::endl;
        if (!pass) return EXIT_FAILURE;

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return EXIT_SUCCESS;
}

/*
 * MIT Licence
 * Copyright (c) 2026, Systems Group, ETH Zurich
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

// HIP device-to-device sustained bandwidth test.
// Output format matches the patched bandwidthTest --dtod --duration, so
// run_amd.sh and parse_gpu_runs.py treat both the same way.
//
// Compile:
//   hipcc hip_bandwidth_test.cpp -o hip_bandwidth_test
//
// Run:
//   ./hip_bandwidth_test --duration=90 --warmup=30 --size=1073741824

#include <hip/hip_runtime.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <numeric>
#include <vector>

#define HIP_CHECK(cmd) do {                                         \
    hipError_t e = (cmd);                                           \
    if (e != hipSuccess) {                                          \
        fprintf(stderr, "HIP error %s at %s:%d\n",                 \
                hipGetErrorString(e), __FILE__, __LINE__);          \
        exit(EXIT_FAILURE);                                         \
    }                                                               \
} while(0)

static double   g_duration_s  = 90.0;
static double   g_warmup_s    = 30.0;
static size_t   g_size        = 1ULL * 1024 * 1024 * 1024;  // 1 GB

static void parse_args(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (strncmp(argv[i], "--duration=", 11) == 0)
            g_duration_s = atof(argv[i] + 11);
        else if (strncmp(argv[i], "--warmup=", 9) == 0)
            g_warmup_s = atof(argv[i] + 9);
        else if (strncmp(argv[i], "--size=", 7) == 0)
            g_size = (size_t)atoll(argv[i] + 7);
        else {
            fprintf(stderr, "Usage: %s [--duration=S] [--warmup=S] [--size=B]\n", argv[0]);
            exit(EXIT_FAILURE);
        }
    }
}

int main(int argc, char** argv) {
    parse_args(argc, argv);

    hipDeviceProp_t prop;
    HIP_CHECK(hipGetDeviceProperties(&prop, 0));
    printf("Device: %s\n", prop.name);
    printf("Buffer: %zu MB   warmup: %.0f s   measure: %.0f s\n\n",
           g_size / (1024*1024), g_warmup_s, g_duration_s - g_warmup_s);

    unsigned char *d_src, *d_dst;
    HIP_CHECK(hipMalloc(&d_src, g_size));
    HIP_CHECK(hipMalloc(&d_dst, g_size));
    HIP_CHECK(hipMemset(d_src, 0xAB, g_size));

    using clk = std::chrono::steady_clock;
    const int BATCH = 20;

    auto t0      = clk::now();
    auto elapsed = [&]() {
        return std::chrono::duration<double>(clk::now() - t0).count();
    };

    // warmup
    printf("Warming up for %.0f s ...\n", g_warmup_s); fflush(stdout);
    while (elapsed() < g_warmup_s) {
        for (int i = 0; i < BATCH; i++)
            HIP_CHECK(hipMemcpy(d_dst, d_src, g_size, hipMemcpyDeviceToDevice));
        HIP_CHECK(hipDeviceSynchronize());
    }
    printf("Warmup done. Measuring for %.0f s ...\n", g_duration_s - g_warmup_s);
    fflush(stdout);

    // measurement
    auto   t_m0        = clk::now();
    auto   t_sec_start = t_m0;
    long long bytes_this_sec = 0;
    std::vector<double> per_sec_bw;
    double measure_s = g_duration_s - g_warmup_s;

    while (std::chrono::duration<double>(clk::now() - t_m0).count() < measure_s) {
        for (int i = 0; i < BATCH; i++)
            HIP_CHECK(hipMemcpy(d_dst, d_src, g_size, hipMemcpyDeviceToDevice));
        HIP_CHECK(hipDeviceSynchronize());

        bytes_this_sec += 2LL * BATCH * (long long)g_size;  // 2x for read+write

        double dt = std::chrono::duration<double>(clk::now() - t_sec_start).count();
        if (dt >= 1.0) {
            double bw = bytes_this_sec / dt / 1e9;
            per_sec_bw.push_back(bw);
            printf("BW_GBps,%.3f\n", bw); fflush(stdout);
            t_sec_start    = clk::now();
            bytes_this_sec = 0;
        }
    }

    // summary
    if (!per_sec_bw.empty()) {
        double mean = std::accumulate(per_sec_bw.begin(), per_sec_bw.end(), 0.0)
                      / per_sec_bw.size();
        double sq = 0;
        for (double v : per_sec_bw) sq += (v - mean) * (v - mean);
        double stddev = per_sec_bw.size() > 1
                        ? std::sqrt(sq / (per_sec_bw.size() - 1)) : 0.0;
        printf("SUMMARY mean=%.3f std=%.3f n=%zu\n", mean, stddev, per_sec_bw.size());
    }

    HIP_CHECK(hipFree(d_src));
    HIP_CHECK(hipFree(d_dst));
    return EXIT_SUCCESS;
}

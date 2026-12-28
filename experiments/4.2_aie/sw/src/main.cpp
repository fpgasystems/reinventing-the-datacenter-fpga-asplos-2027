// GEMM on the AI Engine: C = A * B with 1200 x 1200 matrices, fed from the card memory by the vFPGA in ../hw. Every element of C is compared with
// a reference, which the CPU computes in the exact arithmetic of the AI Engine kernels. The graph is in the device image and runs once the card
// is programmed.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include <linux/mman.h>
#include <boost/program_options.hpp>

#include <coyote/cThread.hpp>

#include "gemm_fmt.h"       // Number format, gemm/<format>/aie
#undef GEMM_M               // fp8 sets it too (gemm_fp8_cfg.h); gemm_layout.h has the general one
#include "gemm_layout.h"    // Matrices <-> streams of the chains

#define DEFAULT_VFPGA_ID 0
#define CLOCK_PERIOD_NS 4
#define TIMEOUT_S 5
#define HUGEPAGE (2 * 1024 * 1024UL)

// Chains i and i + 4 share DDR controller i, which puts every 16 KiB of an address range in the next of 4 banks. With the data of chain
// i + 4 half a round further, the two chains do not use the same bank at the same time
#define N_DDR_MC 4
#define BANK_OFFSET (32 * 1024UL)

// Registers of the vFPGA (gemm_regs.sv)
enum class Registers: uint32_t { START = 0, IN_WORDS = 1, IN_BEATS = 2, OUT_WORDS = 3, OUT_BEATS = 4, CYCLES = 5, WORDS = 8 };

using Clock = std::chrono::steady_clock;

class Gemm {
private:
    coyote::cThread &coyote_thread;
    const uint32_t in_bytes = gemm_in_bytes(), out_bytes = gemm_out_bytes();
    const uint64_t in_part = (in_bytes + BANK_OFFSET + HUGEPAGE - 1) / HUGEPAGE * HUGEPAGE;
    const uint64_t out_part = (out_bytes + BANK_OFFSET + HUGEPAGE - 1) / HUGEPAGE * HUGEPAGE;
    char *mem;

    void write(Registers reg, uint64_t val) { coyote_thread.setCSR(val, static_cast<uint32_t>(reg)); }
    uint64_t read(Registers reg, uint32_t offs = 0) { return coyote_thread.getCSR(static_cast<uint32_t>(reg) + offs); }

    // Buffers in huge pages, and the data in them
    char *in_buffer(uint32_t chain) { return mem + chain * (in_part + out_part); }
    char *out_buffer(uint32_t chain) { return in_buffer(chain) + in_part; }
    char *in(uint32_t chain) { return in_buffer(chain) + chain / N_DDR_MC * BANK_OFFSET; }
    char *out(uint32_t chain) { return out_buffer(chain) + chain / N_DDR_MC * BANK_OFFSET; }

public:
    uint64_t cycles = 0;

    // Chain i uses card stream i, which only reaches the DDR controller of memory block i, i.e., controller i % N_DDR_MC
    Gemm(coyote::cThread &coyote_thread): coyote_thread(coyote_thread) {
        uint64_t size = GEMM_NCH * (in_part + out_part);
        void *ptr = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB | MAP_HUGE_2MB, -1, 0);
        if (ptr == MAP_FAILED) { throw std::runtime_error("Could not allocate " + std::to_string(size / HUGEPAGE) + " huge pages of 2 MiB"); }
        mem = static_cast<char *>(ptr);
        // Two buffers per chain, since the driver only migrates whole buffers
        for (uint32_t i = 0; i < GEMM_NCH; i++) {
            coyote_thread.userMap(in_buffer(i), in_part, i);
            coyote_thread.userMap(out_buffer(i), out_part, i);
        }

        write(Registers::IN_WORDS, gemm_in_words());
        write(Registers::IN_BEATS, (in_bytes + 63) / 64);
        write(Registers::OUT_WORDS, gemm_out_words());
        write(Registers::OUT_BEATS, (out_bytes + 63) / 64);
    }

    // Copies the inputs of all chains to the card
    void load(const gemm_elem_t *A, const gemm_elem_t *Bt) {
        for (uint32_t i = 0; i < GEMM_NCH; i++) {
            gemm_build_chain_input(i, A, Bt, in(i));
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_OFFLOAD, coyote::syncSg{in_buffer(i), in_part});
        }
    }

    // Clears the results on the card
    void clear() {
        for (uint32_t i = 0; i < GEMM_NCH; i++) {
            memset(out(i), 0, out_bytes);
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_OFFLOAD, coyote::syncSg{out_buffer(i), out_part});
        }
    }

    // Copies the results from the card and puts them together to C
    void store(gemm_res_t *C) {
        for (uint32_t i = 0; i < GEMM_NCH; i++) {
            coyote_thread.invoke(coyote::CoyoteOper::LOCAL_SYNC, coyote::syncSg{out_buffer(i), out_part});
            gemm_unscramble(i, out(i), C);
        }
    }

    // Runs n GEMMs back to back; returns the time in ms until the last result is in the card memory
    double run(uint32_t n) {
        coyote_thread.clearCompleted();
        auto begin = Clock::now();
        write(Registers::START, n);
        for (uint32_t j = 0; j < n; j++) {
            for (uint32_t i = 0; i < GEMM_NCH; i++) {
                coyote_thread.invoke(coyote::CoyoteOper::LOCAL_WRITE, coyote::localSg{out(i), out_bytes, coyote::STRM_CARD, i});
                coyote_thread.invoke(coyote::CoyoteOper::LOCAL_READ, coyote::localSg{in(i), in_bytes, coyote::STRM_CARD, i});
            }
        }
        auto posted = Clock::now();
        while (coyote_thread.checkCompleted(coyote::CoyoteOper::LOCAL_WRITE) != n * GEMM_NCH) {
            if (Clock::now() - posted > std::chrono::seconds(TIMEOUT_S)) {
                printf("Timeout; engines still running: 0x%lx\n", read(Registers::START));
                for (uint32_t i = 0; i < GEMM_NCH; i++) {
                    uint64_t words = read(Registers::WORDS, i);
                    printf("  chain %u: %u words to the AI Engine, %u words from it (%u and %u per GEMM)\n", i, uint32_t(words), uint32_t(words >> 32), gemm_in_words(), gemm_out_words());
                }
                throw std::runtime_error("GEMM did not complete; is the graph running?");
            }
        }
        double ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
        cycles = read(Registers::CYCLES);
        return ms;
    }
};

// Number of elements of C that differ from the reference
static size_t compare(const std::vector<gemm_res_t> &C, const std::vector<gemm_res_t> &ref) {
    size_t errors = 0;
    for (size_t i = 0; i < C.size(); i++) {
        if (!gemm_fmt_same(C[i], ref[i]) && errors++ == 0) {
            printf("  first difference: C[%zu][%zu] (chain %d)\n", i / GEMM_N, i % GEMM_N, gemm_chain_of(i / GEMM_N, i % GEMM_N));
        }
    }
    return errors;
}

int main(int argc, char *argv[]) {
    uint32_t n_runs, n_batch, seed;
    boost::program_options::options_description runtime_options("GEMM Options");
    runtime_options.add_options()
        ("runs,r", boost::program_options::value<uint32_t>(&n_runs)->default_value(10), "Number of single GEMMs, each with a check of the result")
        ("batch,b", boost::program_options::value<uint32_t>(&n_batch)->default_value(100), "Number of GEMMs back to back, with a check of the last result")
        ("seed,s", boost::program_options::value<uint32_t>(&seed)->default_value(1), "Seed of the matrices");
    boost::program_options::variables_map command_line_arguments;
    boost::program_options::store(boost::program_options::parse_command_line(argc, argv, runtime_options), command_line_arguments);
    boost::program_options::notify(command_line_arguments);

    printf("GEMM %s: [%d x %d] * [%d x %d], %d chains of %d AI Engine tiles\n", GEMM_FMT_NAME, GEMM_M, GEMM_K, GEMM_K, GEMM_N, GEMM_NCH, GEMM_NT);
    const size_t n_a = size_t(GEMM_M) * GEMM_K, n_b = size_t(GEMM_K) * GEMM_N, n_c = size_t(GEMM_M) * GEMM_N;
    const double ops = 2.0 * GEMM_M * GEMM_N * GEMM_K;
    std::vector<gemm_elem_t> A(n_a), B(n_b), Bt(n_b);
    std::vector<gemm_res_t> C(n_c), ref(n_c);
    gemm_fmt_gen(A.data(), B.data(), GEMM_M, GEMM_K, GEMM_N, seed);
    gemm_transpose_b(B.data(), Bt.data());

    // Reference
    const int n_threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> threads;
    auto begin = Clock::now();
    for (int t = 0; t < n_threads; t++) {
        threads.emplace_back(gemm_ref_rows, A.data(), Bt.data(), ref.data(), int(long(GEMM_M) * t / n_threads), int(long(GEMM_M) * (t + 1) / n_threads));
    }
    for (auto &t: threads) { t.join(); }
    printf("Reference on the CPU (%d threads): %.1f ms\n", n_threads, std::chrono::duration<double, std::milli>(Clock::now() - begin).count());

    coyote::cThread coyote_thread(DEFAULT_VFPGA_ID, getpid());
    Gemm gemm(coyote_thread);
    gemm.load(A.data(), Bt.data());

    // Single GEMMs
    size_t errors = 0;
    double sum = 0, best = 1e9, worst = 0;
    for (uint32_t r = 0; r < n_runs; r++) {
        gemm.clear();
        double ms = gemm.run(1);
        gemm.store(C.data());
        size_t bad = compare(C, ref);
        errors += bad;
        sum += ms, best = std::min(best, ms), worst = std::max(worst, ms);
        printf("Run %2u: %.4f ms (vFPGA: %.4f ms), %zu of %zu elements wrong\n", r, ms, gemm.cycles * CLOCK_PERIOD_NS * 1e-6, bad, n_c);
    }

    // Back to back: the next GEMM's input already flows while the last results of the previous one leave the AI Engine
    gemm.clear();
    double batch = gemm.run(n_batch) / n_batch;
    gemm.store(C.data());
    errors += compare(C, ref);

    const double mbytes_rd = GEMM_NCH * gemm_in_bytes() / 1e6, mbytes_wr = GEMM_NCH * gemm_out_bytes() / 1e6;
    printf("\n%-28s %10s %10s %10s %8s %10s %10s\n", "", "mean [ms]", "min [ms]", "max [ms]", "TOPS", "RD [GB/s]", "WR [GB/s]");
    if (n_runs) {
        double ms = sum / n_runs;
        printf("%-28s %10.4f %10.4f %10.4f %8.2f %10.2f %10.2f\n", "Single GEMM", ms, best, worst, ops / ms / 1e9, mbytes_rd / ms, mbytes_wr / ms);
    }
    printf("%-28s %10.4f %10s %10s %8.2f %10.2f %10.2f\n", (std::to_string(n_batch) + " GEMMs back to back").c_str(), batch, "", "", ops / batch / 1e9, mbytes_rd / batch, mbytes_wr / batch);
    printf("%s\n", errors ? "FAILED" : "PASSED");
    return errors ? EXIT_FAILURE : EXIT_SUCCESS;
}

// swpm.cu — Sliding-Window Pattern Matching with certified FP32 error bounds
// Target: NVIDIA Thor (sm_110, CUDA 13.2), 20 SMs, ~5.37 TFLOPS FP32, 273 GB/s.
//
// Problem
// -------
//   * Pattern P[]: WIN = 64*8*400 = 204,800 fp32 values.
//   * Stream  S[]: 1 GiB fp32 = 268,435,456 values, treated as an in-arriving
//     stream (processed chunk-by-chunk, windows slide continuously across chunk
//     boundaries via a WIN-1 halo).
//   * For every start offset i in [0, N-WIN], compute the matching error
//         SSD(i) = sum_{j=0..WIN-1} ( S[i+j] - P[j] )^2
//     and RMSE(i) = sqrt(SSD(i)/WIN).  A position is a MATCH iff RMSE <= thr.
//
// Error bounding ("bound the error for a find / not-find")
// -------------------------------------------------------
//   SSD is accumulated in FP32.  Summing WIN terms + per-term rounding gives a
//   rigorous worst-case relative bound gamma = (WIN+2)*u / (1-(WIN+2)*u),
//   u = 2^-24 (fp32 unit roundoff).  With T = thr^2 * WIN (the SSD threshold):
//        certified FOUND      if  SSD*(1+gamma) <= T
//        certified NOT-FOUND  if  SSD*(1-gamma) >  T
//        UNCERTAIN            otherwise  -> re-checked exactly in FP64.
//   So the find/not-find verdict is guaranteed correct despite FP32 rounding;
//   only the thin band of width ~2*gamma*T around the threshold is escalated.
//
// Performance
// -----------
//   Compute-bound sliding SSD. Kernel tiles the pattern & stream through shared
//   memory with 4-way register blocking so each shared load feeds many FMAs.
//   H2D copy of chunk k+1 overlaps the matching kernel of chunk k (2 streams).
//
// Build:  nvcc -arch=sm_110 -O3 -lineinfo -o swpm swpm.cu
// Run:    ./swpm            (defaults below; optional: ./swpm <thrRMSE> <chunkMpos>)

#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <cuda_runtime.h>

#define CUDA_OK(call) do { cudaError_t _e=(call); if(_e!=cudaSuccess){ \
  fprintf(stderr,"CUDA error %s:%d: %s\n",__FILE__,__LINE__,cudaGetErrorString(_e)); \
  exit(1);} } while(0)

// ---- problem sizes ----
static const int      WIN = 64*8*400;                 // 204,800
static const size_t   N   = (size_t)1<<28;            // 268,435,456 fp32 = 1 GiB
// positions P = N-WIN+1 computed at runtime.

// ---- kernel tiling ----
#define BLOCK 128           // threads / block
#define RT    4             // contiguous output positions per thread (float4 blocking)
#define B_OUT (BLOCK*RT)    // 512 output positions per block
#define TILE  512           // pattern elements processed per shared tile
#define STR_S (TILE + B_OUT + 4)   // stream elems in shared / tile (+4 pad for float4 overrun)

// ---- match record ----
struct Match { long long pos; float ssd; int status; };  // status: 1=found,0=uncertain

// =====================================================================
// Matching kernel — one block computes B_OUT consecutive window positions.
// chunkBuf holds stream starting at chunkPosStart. A block's positions are
//   pos = blockBase + tid + r*BLOCK,  r=0..RT-1,  blockBase = chunkPosStart + blk*B_OUT
// Window element for (pos, pattern index t+k):  S[pos+t+k] = chunkBuf[(blockBase-chunkPosStart)+off+t+k]
//   with off = tid + r*BLOCK  ->  strS[off+k].
// =====================================================================
__global__ void match_kernel(
    const float* __restrict__ chunkBuf,   // stream slice for this chunk (+halo, +pad)
    const float* __restrict__ pattern,    // WIN fp32, resident
    long long chunkPosStart,              // global position of chunkBuf[0]
    long long chunkPosEnd,                // one-past-last position handled by this chunk
    long long P,                          // total valid positions = N-WIN+1
    float T,                              // SSD threshold = thr^2 * WIN
    float gamma,                          // FP32 rel. error bound
    Match* __restrict__ out, int* __restrict__ outCount, int outCap,
    float* __restrict__ gMinSsd, long long* __restrict__ gMinPos)
{
    __shared__ __align__(16) float patS[TILE];
    __shared__ __align__(16) float strS[STR_S];

    const int tid       = threadIdx.x;
    const long long blockBase = chunkPosStart + (long long)blockIdx.x * B_OUT;
    const long long blockLocal = blockBase - chunkPosStart;   // offset into chunkBuf

    float acc[RT];
    #pragma unroll
    for (int r=0;r<RT;r++) acc[r]=0.0f;

    for (int t=0; t<WIN; t+=TILE) {
        // cooperative loads into shared
        for (int i=tid;i<TILE;i+=BLOCK)    patS[i]=pattern[t+i];
        for (int i=tid;i<STR_S;i+=BLOCK)   strS[i]=chunkBuf[blockLocal + t + i];
        __syncthreads();

        // float4-vectorized inner loop. Thread owns 4 CONTIGUOUS positions
        // (offsets tid*4 + r). For a group of 4 pattern elements starting at
        // k0=4*kk, positions r=0..3 need strS[tid*4 + k0 + r + j] for pattern
        // sub-index j=0..3, i.e. an 8-element window {V0,V1} that shifts by j.
        const float4* __restrict__ strS4 = (const float4*)strS;
        const float4* __restrict__ patS4 = (const float4*)patS;
        float4 Vcur = strS4[tid];               // strS[tid*4 .. +3]
        #pragma unroll
        for (int kk=0; kk<TILE/4; kk++){
            float4 Vnext = strS4[tid + kk + 1]; // one NEW float4 per group (shift register)
            float4 Pp    = patS4[kk];           // patS[4kk .. 4kk+3] (warp-broadcast)
            float aa[8] = {Vcur.x,Vcur.y,Vcur.z,Vcur.w, Vnext.x,Vnext.y,Vnext.z,Vnext.w};
            float pp[4] = {Pp.x,Pp.y,Pp.z,Pp.w};
            #pragma unroll
            for (int j=0;j<4;j++){
                #pragma unroll
                for (int r=0;r<RT;r++){
                    float d = aa[r+j] - pp[j];   // r+j is a compile-time constant
                    acc[r] = fmaf(d,d,acc[r]);
                }
            }
            Vcur = Vnext;
        }
        __syncthreads();
    }

    // classify each of this thread's RT contiguous positions
    #pragma unroll
    for (int r=0;r<RT;r++){
        long long pos = blockBase + tid*RT + r;
        if (pos >= chunkPosEnd || pos >= P) continue;
        float ssd = acc[r];
        // global best-match tracking (for reporting)
        if (ssd < *gMinSsd){ atomicMin((int*)gMinSsd, __float_as_int(ssd)); }
        // certified decision
        if (ssd*(1.0f-gamma) > T) continue;            // certified NOT a match -> drop
        int status = (ssd*(1.0f+gamma) <= T) ? 1 : 0;  // 1 found, 0 uncertain
        int idx = atomicAdd(outCount,1);
        if (idx < outCap){ out[idx].pos=pos; out[idx].ssd=ssd; out[idx].status=status; }
    }
    (void)gMinPos;
}

// Exact FP64 recompute for uncertain positions (tiny count).
__global__ void recheck_fp64(const float* __restrict__ stream, const float* __restrict__ pattern,
                             const long long* __restrict__ pos, int n,
                             double* __restrict__ ssd64)
{
    int i = blockIdx.x;                 // one block per uncertain position
    if (i>=n) return;
    long long p = pos[i];
    __shared__ double red[256];
    double s=0.0;
    for (int j=threadIdx.x;j<WIN;j+=blockDim.x){
        double d = (double)stream[p+j] - (double)pattern[j];
        s += d*d;
    }
    red[threadIdx.x]=s; __syncthreads();
    for (int off=blockDim.x/2; off>0; off>>=1){ if(threadIdx.x<off) red[threadIdx.x]+=red[threadIdx.x+off]; __syncthreads(); }
    if (threadIdx.x==0) ssd64[i]=red[0];
}

// deterministic pseudo-random in [-1,1] from an index (splitmix-ish)
static inline float prand(uint64_t x){
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x>>30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x>>27)) * 0x94D049BB133111EBull;
    x ^= x>>31;
    return ((double)(x>>11)/(double)(1ull<<53))*2.0-1.0;   // ~U[-1,1]
}

int main(int argc, char** argv){
    const float thrRMSE = (argc>1)? atof(argv[1]) : 0.10f;   // match if RMSE<=thr
    const long long CHUNK = (argc>2)? (long long)atof(argv[2])*1024*1024
                                    : (16LL<<20);            // positions / chunk
    const long long P = (long long)N - WIN + 1;
    const double u = ldexp(1.0,-24);                          // fp32 unit roundoff
    const float gamma = (float)(((double)(WIN+2)*u)/(1.0-(double)(WIN+2)*u));
    const float T = thrRMSE*thrRMSE*(float)WIN;              // SSD threshold

    printf("=== Sliding-Window Pattern Matching on Thor (sm_110) ===\n");
    printf("WIN=%d  stream N=%zu (%.2f GiB)  positions P=%lld\n", WIN, N, N*4.0/(1<<30), P);
    printf("thr RMSE=%.4f -> SSD threshold T=%.2f | FP32 error bound gamma=%.3e (%.4f%%)\n",
           thrRMSE, T, gamma, gamma*100.0);

    // ---- generate 1 GiB stream in pinned host memory (random) + embed 3 patterns ----
    float* hStream; CUDA_OK(cudaHostAlloc(&hStream, N*sizeof(float), cudaHostAllocDefault));
    float* hPattern = (float*)malloc(WIN*sizeof(float));
    for (int j=0;j<WIN;j++) hPattern[j]=prand(0xABCDEF00ull + j);
    printf("generating %.2f GiB stream ...\n", N*4.0/(1<<30)); fflush(stdout);
    #pragma omp parallel for schedule(static)
    for (long long i=0;i<(long long)N;i++) hStream[i]=prand(i);

    // embed patterns: (offset, perturbation stddev). last one is borderline -> UNCERTAIN.
    struct Emb{ long long off; float pert; };
    Emb emb[3] = { {  12345678LL, 0.02f },      // clear match
                   { 150000000LL, 0.05f },      // clear match
                   { 240000000LL, 0.0999f } };  // right at threshold -> uncertain band
    for (int e=0;e<3;e++){
        for (int j=0;j<WIN;j++)
            hStream[emb[e].off+j] = hPattern[j] + emb[e].pert*prand(0x5000000000ull+e*WIN+j);
        printf("  embedded pattern @%lld  pert=%.4f (expected RMSE~%.4f)\n",
               emb[e].off, emb[e].pert, emb[e].pert*0.577f); // U[-1,1]*pert -> rms ~ pert/sqrt3
    }

    // ---- device buffers ----
    float* dPattern; CUDA_OK(cudaMalloc(&dPattern, WIN*sizeof(float)));
    CUDA_OK(cudaMemcpy(dPattern,hPattern,WIN*sizeof(float),cudaMemcpyHostToDevice));

    long long numBlocksMax = (CHUNK + B_OUT - 1)/B_OUT;
    long long bufElems = numBlocksMax*B_OUT + WIN + B_OUT;   // positions span + window + pad
    float* dBuf[2]; for(int b=0;b<2;b++){ CUDA_OK(cudaMalloc(&dBuf[b],bufElems*sizeof(float)));
                                          CUDA_OK(cudaMemset(dBuf[b],0,bufElems*sizeof(float))); }
    float* dStreamFull=nullptr;   // for FP64 recheck we need contiguous stream on device
    const int OUTCAP=1<<20;
    Match* dOut; CUDA_OK(cudaMalloc(&dOut,OUTCAP*sizeof(Match)));
    int* dOutCount; CUDA_OK(cudaMalloc(&dOutCount,sizeof(int))); CUDA_OK(cudaMemset(dOutCount,0,sizeof(int)));
    float* dMinSsd; CUDA_OK(cudaMalloc(&dMinSsd,sizeof(float)));
    { float big=3.4e38f; CUDA_OK(cudaMemcpy(dMinSsd,&big,sizeof(float),cudaMemcpyHostToDevice)); }
    long long* dMinPos; CUDA_OK(cudaMalloc(&dMinPos,sizeof(long long)));

    cudaStream_t st[2]; for(int b=0;b<2;b++) CUDA_OK(cudaStreamCreate(&st[b]));

    long long numChunks = (P + CHUNK - 1)/CHUNK;
    printf("streaming: %lld chunks x %lld positions, buf=%.1f MB x2, %lld blocks/chunk\n",
           numChunks, CHUNK, bufElems*4.0/1e6, numBlocksMax);

    cudaEvent_t t0,t1; CUDA_OK(cudaEventCreate(&t0)); CUDA_OK(cudaEventCreate(&t1));
    CUDA_OK(cudaEventRecord(t0));

    for (long long c=0;c<numChunks;c++){
        int b = c&1;
        long long posStart = c*CHUNK;
        long long posEnd   = posStart+CHUNK; if(posEnd>P) posEnd=P;
        long long nBlocks  = (posEnd-posStart + B_OUT -1)/B_OUT;
        long long needElems= nBlocks*B_OUT + WIN;               // stream elems this chunk reads
        long long haveElems= (long long)N - posStart; if(haveElems>needElems) haveElems=needElems;
        long long padElems = bufElems - haveElems;
        // stream-in: async copy of this chunk's slice (halo included since slices overlap)
        CUDA_OK(cudaMemcpyAsync(dBuf[b], hStream+posStart, haveElems*sizeof(float),
                                cudaMemcpyHostToDevice, st[b]));
        if (padElems>0) CUDA_OK(cudaMemsetAsync(dBuf[b]+haveElems,0,padElems*sizeof(float),st[b]));
        match_kernel<<<(unsigned)nBlocks,BLOCK,0,st[b]>>>(
            dBuf[b],dPattern,posStart,posEnd,P,T,gamma,dOut,dOutCount,OUTCAP,dMinSsd,dMinPos);
    }
    CUDA_OK(cudaGetLastError());
    CUDA_OK(cudaDeviceSynchronize());
    CUDA_OK(cudaEventRecord(t1)); CUDA_OK(cudaEventSynchronize(t1));
    float ms=0; CUDA_OK(cudaEventElapsedTime(&ms,t0,t1));

    // ---- gather results ----
    int outCount=0; CUDA_OK(cudaMemcpy(&outCount,dOutCount,sizeof(int),cudaMemcpyDeviceToHost));
    int nStore = outCount<OUTCAP?outCount:OUTCAP;
    Match* hOut=(Match*)malloc((size_t)nStore*sizeof(Match));
    CUDA_OK(cudaMemcpy(hOut,dOut,(size_t)nStore*sizeof(Match),cudaMemcpyDeviceToHost));
    float minSsd; CUDA_OK(cudaMemcpy(&minSsd,dMinSsd,sizeof(float),cudaMemcpyDeviceToHost));

    // ---- FP64 recheck of uncertain positions ----
    int nUnc=0; for(int i=0;i<nStore;i++) if(hOut[i].status==0) nUnc++;
    if (nUnc>0){
        // need full stream on device for the recheck kernel; allocate & copy (1 GiB fits in 132 GB)
        CUDA_OK(cudaMalloc(&dStreamFull,N*sizeof(float)));
        CUDA_OK(cudaMemcpy(dStreamFull,hStream,N*sizeof(float),cudaMemcpyHostToDevice));
        long long* hUpos=(long long*)malloc(nUnc*sizeof(long long));
        int k=0; for(int i=0;i<nStore;i++) if(hOut[i].status==0) hUpos[k++]=hOut[i].pos;
        long long* dUpos; CUDA_OK(cudaMalloc(&dUpos,nUnc*sizeof(long long)));
        CUDA_OK(cudaMemcpy(dUpos,hUpos,nUnc*sizeof(long long),cudaMemcpyHostToDevice));
        double* dS64; CUDA_OK(cudaMalloc(&dS64,nUnc*sizeof(double)));
        recheck_fp64<<<nUnc,256>>>(dStreamFull,dPattern,dUpos,nUnc,dS64);
        CUDA_OK(cudaDeviceSynchronize());
        double* hS64=(double*)malloc(nUnc*sizeof(double));
        CUDA_OK(cudaMemcpy(hS64,dS64,nUnc*sizeof(double),cudaMemcpyDeviceToHost));
        // resolve
        k=0; for(int i=0;i<nStore;i++) if(hOut[i].status==0){ hOut[i].status = (hS64[k]<=T)?1:2; k++; } // 2 = resolved-not
        free(hUpos); free(hS64); cudaFree(dUpos); cudaFree(dS64);
    }

    // ---- report ----
    int nFound=0,nResolvedNot=0;
    for(int i=0;i<nStore;i++){ if(hOut[i].status==1) nFound++; else if(hOut[i].status==2) nResolvedNot++; }
    double flop = 3.0*(double)P*(double)WIN;
    double tflops = flop/(ms*1e-3)/1e12;
    double peak = 20.0*128*2*1.048e9/1e12;                 // 5.37 TFLOPS
    double gbps_read = ((double)P*WIN/B_OUT + (double)P)*4.0 /(ms*1e-3)/1e9;

    printf("\n=== RESULT ===\n");
    printf("elapsed %.1f ms | %.2f TFLOP/s (%.1f%% of %.2f TFLOP/s FP32 peak) | ~%.0f GB/s stream reads\n",
           ms, tflops, 100*tflops/peak, peak, gbps_read);
    printf("candidate positions (RMSE within uncertainty band of thr): %d  (uncertain re-checked in FP64: %d)\n",
           outCount, nUnc);
    printf("MATCHES FOUND: %d   (FP64-resolved not-a-match: %d)\n", nFound, nResolvedNot);
    printf("global best SSD=%.4f -> best RMSE=%.5f\n", minSsd, sqrt(minSsd/WIN));
    for(int i=0;i<nStore && i<32;i++){
        const char* s = hOut[i].status==1?"FOUND(certified/resolved)":hOut[i].status==2?"not-a-match(fp64)":"uncertain";
        printf("  pos=%lld  SSD=%.4f  RMSE=%.5f  -> %s\n",
               hOut[i].pos, hOut[i].ssd, sqrt(hOut[i].ssd/WIN), s);
    }
    // verify embedded matches were located
    printf("\nverification vs embedded ground truth:\n");
    for(int e=0;e<3;e++){
        int hit=0; for(int i=0;i<nStore;i++) if(hOut[i].pos==emb[e].off && hOut[i].status==1){hit=1;break;}
        printf("  @%lld pert=%.4f  -> %s\n", emb[e].off, emb[e].pert, hit?"detected":"NOT detected (below thr? expected for borderline)");
    }

    return 0;
}

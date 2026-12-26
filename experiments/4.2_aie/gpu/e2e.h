// e2e.h - end-to-end time of ONE GEMM call, counting only the work that has to happen:
//   CPU issues the GEMM -> GPU reads A,B from DRAM -> computes -> writes the result to memory
//   -> CPU sees the call complete.
// No CPU<->GPU copies: on Jetson Thor the CPU and GPU share the same DRAM, so the GPU can work
// directly on buffers the CPU reads and writes. Before every call (untimed) the L2 cache is flushed
// by READING a buffer 2x the L2 size, so the inputs are not cache-hot and the GEMM does not pay for
// writing back someone else's dirty lines. Measured for each kind of memory the matrices can live in;
// every kind's output is compared bit-for-bit with a reference.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cuda_runtime.h>

#define E2E_CK(x) do{cudaError_t e_=(x); if(e_){printf("CUDA %s:%d %s\n",__FILE__,__LINE__,cudaGetErrorString(e_));exit(1);}}while(0)

enum { E2E_MALLOC=0, E2E_DEVICE, E2E_PINNED, E2E_MANAGED, E2E_KINDS };
static const char* e2e_name[E2E_KINDS]={
  "plain malloc memory (CPU reads result)",
  "cudaMalloc          (GPU-only result) ",
  "cudaMallocHost      (CPU reads result)",
  "cudaMallocManaged   (CPU reads result)"};

struct E2EResult { bool ran=false, correct=false; double med=0, best=0, gpu=0; };

__global__ void e2e_l2_flush(const int4* __restrict__ p, size_t n, int* sink){
  int4 a=make_int4(0,0,0,0);
  for(size_t i=blockIdx.x*(size_t)blockDim.x+threadIdx.x;i<n;i+=(size_t)gridDim.x*blockDim.x){
    int4 v=p[i]; a.x^=v.x; a.y^=v.y; a.z^=v.z; a.w^=v.w; }
  if((a.x^a.y^a.z^a.w)==0x7fffffff) *sink=a.x;          // keeps the loads from being optimized away
}

static double e2e_median(std::vector<double> v){ std::sort(v.begin(),v.end()); return v[v.size()/2]; }
static void* e2e_alloc(int k,size_t b){
  void* p=nullptr; size_t r=(b+4095)/4096*4096;
  if(k==E2E_DEVICE) E2E_CK(cudaMalloc(&p,r));
  else if(k==E2E_PINNED) E2E_CK(cudaMallocHost(&p,r));
  else if(k==E2E_MANAGED) E2E_CK(cudaMallocManaged(&p,r));
  else p=aligned_alloc(4096,r);
  return p;
}
static void e2e_free(int k,void* p){
  if(k==E2E_DEVICE||k==E2E_MANAGED) cudaFree(p); else if(k==E2E_PINNED) cudaFreeHost(p); else free(p);
}

// gemm(stream, A, B, D) enqueues one GEMM reading A,B and writing D; returns false if it cannot launch.
// refD: expected output bytes (bD of them).
template<class Launch>
static std::vector<E2EResult> e2e_measure(Launch gemm, const void* srcA,size_t bA, const void* srcB,size_t bB,
                                          size_t bD, const void* refD, int iters=200)
{
  std::vector<E2EResult> res(E2E_KINDS);
  int pageable=0,l2=0,nsm=0;
  cudaDeviceGetAttribute(&pageable,cudaDevAttrPageableMemoryAccess,0);
  cudaDeviceGetAttribute(&l2,cudaDevAttrL2CacheSize,0);
  cudaDeviceGetAttribute(&nsm,cudaDevAttrMultiProcessorCount,0);
  size_t fb=2*(size_t)l2; void* flush; int* sink;
  E2E_CK(cudaMalloc(&flush,fb)); E2E_CK(cudaMemset(flush,1,fb)); E2E_CK(cudaMalloc(&sink,4));
  cudaStream_t s; E2E_CK(cudaStreamCreateWithFlags(&s,cudaStreamNonBlocking));
  cudaEvent_t e0,e1; E2E_CK(cudaEventCreate(&e0)); E2E_CK(cudaEventCreate(&e1));
  std::vector<unsigned char> out(bD);
  for(int k=0;k<E2E_KINDS;k++){
    if(k==E2E_MALLOC && !pageable) continue;             // GPU cannot touch pageable memory here
    void *A=e2e_alloc(k,bA),*B=e2e_alloc(k,bB),*D=e2e_alloc(k,bD);
    if(k==E2E_DEVICE){ E2E_CK(cudaMemcpy(A,srcA,bA,cudaMemcpyHostToDevice)); E2E_CK(cudaMemcpy(B,srcB,bB,cudaMemcpyHostToDevice));
                       E2E_CK(cudaMemset(D,0,bD)); }
    else { memcpy(A,srcA,bA); memcpy(B,srcB,bB); memset(D,0,bD); }   // the CPU writes the inputs itself
    std::vector<double> wall,gpu; bool ok=true;
    for(int i=0;i<iters+5 && ok;i++){                    // first 5 = warmup
      e2e_l2_flush<<<nsm*8,256,0,s>>>((const int4*)flush,fb/16,sink); E2E_CK(cudaStreamSynchronize(s));   // not timed
      auto t0=std::chrono::high_resolution_clock::now();
      E2E_CK(cudaEventRecord(e0,s));
      if(!gemm(s,A,B,D)){ ok=false; break; }
      E2E_CK(cudaEventRecord(e1,s));
      cudaError_t r=cudaStreamSynchronize(s);
      double us=std::chrono::duration<double,std::micro>(std::chrono::high_resolution_clock::now()-t0).count();
      if(r){ printf("%s: %s\n",e2e_name[k],cudaGetErrorString(r)); ok=false; break; }
      if(i<5) continue;
      float g; E2E_CK(cudaEventElapsedTime(&g,e0,e1)); wall.push_back(us/1e3); gpu.push_back(g);
    }
    if(ok && !wall.empty()){
      E2EResult& R=res[k]; R.ran=true;
      R.med=e2e_median(wall); R.best=*std::min_element(wall.begin(),wall.end()); R.gpu=e2e_median(gpu);
      if(k==E2E_DEVICE) E2E_CK(cudaMemcpy(out.data(),D,bD,cudaMemcpyDeviceToHost)); else memcpy(out.data(),D,bD);
      R.correct = memcmp(out.data(),refD,bD)==0;
    }
    e2e_free(k,A); e2e_free(k,B); e2e_free(k,D);
  }
  cudaEventDestroy(e0); cudaEventDestroy(e1); cudaStreamDestroy(s); cudaFree(flush); cudaFree(sink);
  return res;
}

static void e2e_print_all(const std::vector<E2EResult>& r, double ops, const char* unit, double scale, size_t bIn, size_t bOut){
  printf("  END-TO-END, one call at a time (CPU issues GEMM -> result in memory -> CPU sees completion;\n"
         "  inputs %.2f MB + output %.2f MB start in DRAM, L2 flushed before each call, no CPU<->GPU copies):\n",
         bIn/1e6,bOut/1e6);
  for(int k=0;k<E2E_KINDS;k++){
    if(!r[k].ran){ printf("    %s  not available\n",e2e_name[k]); continue; }
    printf("    %s  median %.4f ms  best %.4f ms  ->  %8.2f %s   (GPU part %.4f ms)  output %s\n",
           e2e_name[k],r[k].med,r[k].best,ops/(r[k].med*1e-3)/scale,unit,r[k].gpu,r[k].correct?"exact":"MISMATCH");
  }
}

// The reported end-to-end number: ordinary CPU memory (nothing extra needed) if the GPU can use it,
// otherwise cudaMalloc memory.
static int e2e_final_kind(const std::vector<E2EResult>& r){
  return (r[E2E_MALLOC].ran && r[E2E_MALLOC].correct) ? E2E_MALLOC : E2E_DEVICE;
}

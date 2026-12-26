// Large-buffer memory bandwidth microbenchmark for Jetson Thor (unified LPDDR5X).
// Buffers are sized well above the 32 MB L2 so we measure true DRAM bandwidth.
#include <cuda_runtime.h>
#include <cstdio>
#include <cstdlib>

#define CK(x) do{ cudaError_t e=(x); if(e!=cudaSuccess){ \
  printf("CUDA error %s at %d: %s\n",#x,__LINE__,cudaGetErrorString(e)); exit(1);} }while(0)

static float time_copy(void* dst, const void* src, size_t bytes, cudaMemcpyKind k, int iters){
  cudaEvent_t a,b; CK(cudaEventCreate(&a)); CK(cudaEventCreate(&b));
  CK(cudaMemcpy(dst,src,bytes,k)); CK(cudaDeviceSynchronize());      // warmup
  CK(cudaEventRecord(a));
  for(int i=0;i<iters;i++) CK(cudaMemcpy(dst,src,bytes,k));
  CK(cudaEventRecord(b)); CK(cudaEventSynchronize(b));
  float ms=0; CK(cudaEventElapsedTime(&ms,a,b));
  CK(cudaEventDestroy(a)); CK(cudaEventDestroy(b));
  return ms/iters;
}

int main(){
  size_t bytes = 1024ull*1024*1024;   // 1 GiB
  int iters = 30;
  printf("Buffer = %.0f MiB, iters = %d (L2 = 32 MiB, so this is DRAM-bound)\n\n",
         bytes/1048576.0, iters);

  void *d_a,*d_b,*h_pin,*h_pageable;
  CK(cudaMalloc(&d_a,bytes)); CK(cudaMalloc(&d_b,bytes));
  CK(cudaHostAlloc(&h_pin,bytes,cudaHostAllocDefault));
  h_pageable = malloc(bytes);
  CK(cudaMemset(d_a,1,bytes)); CK(cudaMemset(d_b,2,bytes));

  // Device-to-device moves 'bytes' read + 'bytes' written -> 2*bytes of DRAM traffic.
  float ms = time_copy(d_b,d_a,bytes,cudaMemcpyDeviceToDevice,iters);
  printf("  Device <-> Device (D2D)   : %8.1f GB/s   (%.3f ms, counts R+W traffic)\n",
         2.0*bytes/(ms*1e-3)/1e9, ms);

  ms = time_copy(d_a,h_pin,bytes,cudaMemcpyHostToDevice,iters);
  printf("  Host(pinned)  -> Device   : %8.1f GB/s   (%.3f ms)\n", bytes/(ms*1e-3)/1e9, ms);
  ms = time_copy(h_pin,d_a,bytes,cudaMemcpyDeviceToHost,iters);
  printf("  Device -> Host(pinned)    : %8.1f GB/s   (%.3f ms)\n", bytes/(ms*1e-3)/1e9, ms);

  ms = time_copy(d_a,h_pageable,bytes,cudaMemcpyHostToDevice,iters);
  printf("  Host(pageable)-> Device   : %8.1f GB/s   (%.3f ms)\n", bytes/(ms*1e-3)/1e9, ms);
  ms = time_copy(h_pageable,d_a,bytes,cudaMemcpyDeviceToHost,iters);
  printf("  Device -> Host(pageable)  : %8.1f GB/s   (%.3f ms)\n", bytes/(ms*1e-3)/1e9, ms);

  cudaFree(d_a); cudaFree(d_b); cudaFreeHost(h_pin); free(h_pageable);
  return 0;
}

// int_gemm.cu - INT32 and INT16 GEMM on Thor's CUDA cores (no NVIDIA tensor core does INT16).
// The kernel is the original i32gemm.cu kernel (openpi-thor/nvfp4-thor) with the input element type
// made a template parameter: int32 or int16 inputs, int32 accumulate, int32 output.
//
//   ./int_gemm [-v] [int32|int16|all] [size]   (default: all 1200)
// Default output is only the final end-to-end result (see e2e.h); -v prints every measurement.
#include <cstdio>
#include <cstdlib>
#include <cuda_runtime.h>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <cctype>
#include <vector>
#include "e2e.h"
#define CK(x) do{cudaError_t e=(x); if(e){printf("CUDA %d:%s\n",__LINE__,cudaGetErrorString(e));exit(1);}}while(0)
#define T 16
// C[MxN] = A[MxK] * B[KxN], tiled shared-memory (CUDA-core IMAD); inputs Tin, accumulate + output int32
template<class Tin>
__global__ void gemm_int(const Tin* A,const Tin* B,int* C,int M,int N,int K){
  __shared__ Tin As[T][T], Bs[T][T];
  int row=blockIdx.y*T+threadIdx.y, col=blockIdx.x*T+threadIdx.x;
  int acc=0;
  for(int t=0;t<(K+T-1)/T;++t){
    int ak=t*T+threadIdx.x, bk=t*T+threadIdx.y;
    As[threadIdx.y][threadIdx.x]=(row<M&&ak<K)?A[row*K+ak]:Tin(0);
    Bs[threadIdx.y][threadIdx.x]=(bk<K&&col<N)?B[bk*N+col]:Tin(0);
    __syncthreads();
    #pragma unroll
    for(int k=0;k<T;++k) acc+=(int)As[threadIdx.y][k]*(int)Bs[k][threadIdx.x];
    __syncthreads();
  }
  if(row<M&&col<N) C[row*N+col]=acc;
}

template<class Tin>
static int run(const char* tag, bool verbose, int M,int N,int K){
  size_t sA=(size_t)M*K,sB=(size_t)K*N,sC=(size_t)M*N, eb=sizeof(Tin);
  Tin *A,*B; int *C; CK(cudaMalloc(&A,sA*eb));CK(cudaMalloc(&B,sB*eb));CK(cudaMalloc(&C,sC*4));
  CK(cudaMemset(A,1,sA*eb));CK(cudaMemset(B,1,sB*eb));          // data resident on GPU
  dim3 blk(T,T), grd((N+T-1)/T,(M+T-1)/T);
  gemm_int<Tin><<<grd,blk>>>(A,B,C,M,N,K); CK(cudaDeviceSynchronize());  // warmup
  double ops=2.0*M*N*K;
  // reference output: every input byte is 0x01 (v = 0x01010101 for int32, 0x0101 for int16),
  // so every output element is K * v*v (mod 2^32)
  std::vector<int> ref(sC); CK(cudaMemcpy(ref.data(),C,sC*4,cudaMemcpyDeviceToHost));
  uint32_t v=0; memset(&v,1,eb); uint32_t want=(uint32_t)K*(v*v);
  for(size_t i=0;i<sC;i++) if((uint32_t)ref[i]!=want){ printf("%s GEMM: wrong result at %zu\n",tag,i); return 1; }
  if(verbose){
    cudaEvent_t evs,eve; CK(cudaEventCreate(&evs)); CK(cudaEventCreate(&eve));
    // THROUGHPUT: 200 back-to-back, one sync
    int IT=200; for(int w=0;w<10;w++)gemm_int<Tin><<<grd,blk>>>(A,B,C,M,N,K); CK(cudaDeviceSynchronize());
    CK(cudaEventRecord(evs)); for(int i=0;i<IT;i++)gemm_int<Tin><<<grd,blk>>>(A,B,C,M,N,K);
    CK(cudaEventRecord(eve)); CK(cudaEventSynchronize(eve));
    float tot; CK(cudaEventElapsedTime(&tot,evs,eve)); double thr=tot/IT;
    // LATENCY incl launch overhead: CPU wall-clock around launch+sync (data already in memory)
    double wlat=1e30,wsum=0; int WI=1000;
    for(int i=0;i<WI;i++){ auto t0=std::chrono::high_resolution_clock::now();
      gemm_int<Tin><<<grd,blk>>>(A,B,C,M,N,K); CK(cudaDeviceSynchronize());
      double us=std::chrono::duration<double,std::micro>(std::chrono::high_resolution_clock::now()-t0).count();
      if(us<wlat)wlat=us; wsum+=us; }
    printf("%s GEMM %d^3 (CUDA cores, %s inputs, int32 accumulate/output; data resident):\n",tag,M,eb==4?"int32":"int16");
    printf("  THROUGHPUT: %.4f ms/GEMM  ->  %.1f GIOP/s (%.1f GMAC/s)\n",
           thr, ops/(thr*1e-3)/1e9, (double)M*N*K/(thr*1e-3)/1e9);
    printf("  LATENCY (incl launch): best %.4f ms  avg %.4f ms  ->  %.1f GIOP/s (best)\n",
           wlat/1e3, wsum/WI/1e3, ops/(wlat*1e-6)/1e9);
    cudaEventDestroy(evs); cudaEventDestroy(eve);
  } else {
    for(int w=0;w<300;w++) gemm_int<Tin><<<grd,blk>>>(A,B,C,M,N,K);   // ~1 s so the GPU clock is up
    CK(cudaDeviceSynchronize());
  }
  // END-TO-END, only the necessary work (host data = same bytes as the cudaMemset above)
  std::vector<Tin> hA(sA), hB(sB); memset(hA.data(),1,sA*eb); memset(hB.data(),1,sB*eb);
  auto r=e2e_measure([&](cudaStream_t s, void* a, void* b, void* d){
               gemm_int<Tin><<<grd,blk,0,s>>>((const Tin*)a,(const Tin*)b,(int*)d,M,N,K); return cudaGetLastError()==cudaSuccess; },
             hA.data(),sA*eb, hB.data(),sB*eb, sC*4, ref.data());
  if(verbose) e2e_print_all(r,ops,"GIOP/s",1e9,(sA+sB)*eb,sC*4);
  cudaFree(A); cudaFree(B); cudaFree(C);
  int k=e2e_final_kind(r);
  if(!r[k].correct){ printf("%s GEMM: end-to-end output mismatch\n",tag); return 1; }
  printf("%-5s GEMM %dx%dx%d: %.4f ms end-to-end  (%.1f GIOP/s)\n",tag,M,N,K,r[k].med,ops/(r[k].med*1e-3)/1e9);
  return 0;
}

int main(int argc,char**argv){
  bool verbose=false; const char* which="all"; int M=1200,N=1200,K=1200;
  for(int i=1;i<argc;i++){
    if(!strcmp(argv[i],"-v")) verbose=true;
    else if(isdigit((unsigned char)argv[i][0])) M=N=K=atoi(argv[i]);
    else which=argv[i];
  }
  bool all=!strcmp(which,"all"), i32=!strcmp(which,"int32"), i16=!strcmp(which,"int16");
  if(!all && !i32 && !i16){ fprintf(stderr,"usage: %s [-v] [int32|int16|all] [size]\n",argv[0]); return 2; }
  int rc=0;
  if(all||i32) rc|=run<int>("INT32",verbose,M,N,K);
  if(all||i16) rc|=run<int16_t>("INT16",verbose,M,N,K);
  return rc;
}

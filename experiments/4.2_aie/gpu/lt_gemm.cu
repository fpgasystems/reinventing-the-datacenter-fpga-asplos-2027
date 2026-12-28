// lt_gemm.cu - BF16, FP8 (e4m3) and INT8 tensor-core GEMM on Jetson Thor (sm_110), tuned for one shape.
//
// D[MxN] = A[MxK] * B[KxN] through cuBLASLt, with an autotuning search over kernel configs:
//   1. every algo the cuBLASLt heuristic returns, plus
//   2. an exhaustive enumeration: algo id x tile x stages x CTA swizzle x custom option
//      x split-K (1..16) x reduction scheme, each validated with cublasLtMatmulAlgoCheck.
// Every valid candidate is timed; the fastest few are re-timed, and the winner is benchmarked
// with the same methodology as int_gemm.cu (THROUGHPUT = 200 back-to-back launches / one sync,
// LATENCY = 1000 x CPU wall-clock launch+sync, data resident on the GPU). The untuned default
// (heuristic #0) is benchmarked the same way, so the gain from tuning is visible.
//
// Layout is "TN" (A is K-major, B is K-major; i.e. y = x @ W^T like nn.Linear), which cuBLASLt
// requires for FP8 and INT8. BF16/FP8: FP32 accumulate, BF16 output. INT8: int8 x int8 inputs,
// INT32 accumulate, INT32 output (exact).
//
//   nvcc -O3 -std=c++17 -arch=sm_110 lt_gemm.cu -lcublasLt -o lt_gemm
//   ./lt_gemm [-v] [bf16|fp8|int8|all] [M [N K]]     (default: all 1200 1200 1200)
// Default output is only the final end-to-end result (see e2e.h); -v prints everything.
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <chrono>
#include <vector>
#include <string>
#include <set>
#include <tuple>
#include <algorithm>
#include <random>
#include <cuda_runtime.h>
#include <cuda_bf16.h>
#include <cuda_fp8.h>
#include <cublasLt.h>
#include "e2e.h"

#define CK(x) do{cudaError_t e=(x); if(e){printf("CUDA %d:%s\n",__LINE__,cudaGetErrorString(e));exit(1);}}while(0)
#define LK(x) do{cublasStatus_t s=(x); if(s){printf("cuBLASLt err %d at %d\n",(int)s,__LINE__);exit(1);}}while(0)

static const size_t WS_BYTES = 64ull << 20;   // workspace for split-K / reductions
static bool g_verbose = false;                // -v: print the search, kernel configs and all measurements
#define VP(...) do{ if(g_verbose) printf(__VA_ARGS__); }while(0)

// Average SM clock over a burst: every SM records (clock64, %globaltimer) just before and just after
// the burst; per SM, delta-cycles / delta-ns = the clock it actually ran at (including any hardware
// throttling, which the devfreq governor does not see).
__global__ void sm_stamp(unsigned long long* out){
  unsigned smid; asm volatile("mov.u32 %0, %%smid;":"=r"(smid));
  long long c=clock64(); unsigned long long g; asm volatile("mov.u64 %0, %%globaltimer;":"=l"(g));
  if(threadIdx.x==0 && smid<256){ out[2*smid]=(unsigned long long)c; out[2*smid+1]=g; }
}

struct Cfg { int id, tile, stages, splitk, red, swz, custom, inner, cluster; };
static Cfg readCfg(const cublasLtMatmulAlgo_t& a) {
  Cfg c{}; size_t w;
  auto g=[&](cublasLtMatmulAlgoConfigAttributes_t at, int& v){ uint32_t u=0;
    // attributes are int32/uint32/uint16; read into a zeroed 4-byte buffer
    if(cublasLtMatmulAlgoConfigGetAttribute(&a,at,&u,sizeof u,&w)==0) v=(int)u; else v=-1; };
  g(CUBLASLT_ALGO_CONFIG_ID,c.id); g(CUBLASLT_ALGO_CONFIG_TILE_ID,c.tile);
  g(CUBLASLT_ALGO_CONFIG_STAGES_ID,c.stages); g(CUBLASLT_ALGO_CONFIG_SPLITK_NUM,c.splitk);
  g(CUBLASLT_ALGO_CONFIG_REDUCTION_SCHEME,c.red); g(CUBLASLT_ALGO_CONFIG_CTA_SWIZZLING,c.swz);
  g(CUBLASLT_ALGO_CONFIG_CUSTOM_OPTION,c.custom); g(CUBLASLT_ALGO_CONFIG_INNER_SHAPE_ID,c.inner);
  g(CUBLASLT_ALGO_CONFIG_CLUSTER_SHAPE_ID,c.cluster);
  return c;
}
static std::string cfgStr(const Cfg& c) {
  char b[200]; snprintf(b,sizeof b,"algo=%d tile=%d stages=%d splitK=%d red=%d swizzle=%d custom=%d inner=%d cluster=%d",
    c.id,c.tile,c.stages,c.splitk,c.red,c.swz,c.custom,c.inner,c.cluster);
  return b;
}

struct Cand { cublasLtMatmulAlgo_t algo; Cfg cfg; std::string src; double ms; };

struct Problem {
  const char* name; cudaDataType_t ab, dt;          // input (A,B) and output (D) types
  cublasComputeType_t ct; cudaDataType_t st;        // compute and scale (alpha/beta) types
  int M,N,K;
  cublasLtHandle_t lt; cublasLtMatmulDesc_t op; cublasLtMatrixLayout_t la,lb,ld;
  void *A,*B,*D,*ws;
  float alpha=1.f, beta=0.f; int32_t ialpha=1, ibeta=0;   // INT8 uses int32 alpha/beta
  cublasStatus_t run(const cublasLtMatmulAlgo_t* algo, cudaStream_t s=0) {
    bool i=st==CUDA_R_32I;
    return cublasLtMatmul(lt,op,i?(const void*)&ialpha:&alpha,A,la,B,lb,i?(const void*)&ibeta:&beta,
                          D,ld,D,ld,algo,ws,WS_BYTES,s);
  }
};

// per-call ms of `reps` back-to-back launches (after `warm` warmups); <0 if the launch fails
static double timeBackToBack(Problem& P, const cublasLtMatmulAlgo_t* a, int warm, int reps) {
  static cudaEvent_t e0=nullptr,e1=nullptr;
  if(!e0){ CK(cudaEventCreate(&e0)); CK(cudaEventCreate(&e1)); }
  for(int i=0;i<warm;i++) if(P.run(a)) return -1;
  if(cudaDeviceSynchronize()) return -1;
  CK(cudaEventRecord(e0)); for(int i=0;i<reps;i++) P.run(a); CK(cudaEventRecord(e1));
  if(cudaEventSynchronize(e1)) return -1;
  float t; CK(cudaEventElapsedTime(&t,e0,e1)); return t/reps;
}

static std::vector<int> capArray(const cublasLtMatmulAlgo_t& a, cublasLtMatmulAlgoCapAttributes_t at) {
  size_t w=0; std::vector<int> v;
  if(cublasLtMatmulAlgoCapGetAttribute(&a,at,nullptr,0,&w)==0 && w) {
    v.resize(w/sizeof(int)); cublasLtMatmulAlgoCapGetAttribute(&a,at,v.data(),w,&w);
  }
  if(v.empty()) v.push_back(0);   // 0 == *_UNDEFINED -> let the library choose
  return v;
}
template<class T> static T capScalar(const cublasLtMatmulAlgo_t& a, cublasLtMatmulAlgoCapAttributes_t at) {
  T v{}; size_t w; cublasLtMatmulAlgoCapGetAttribute(&a,at,&v,sizeof v,&w); return v;
}

static std::vector<Cand> collect(Problem& P, int& nHeur, int& nChecked) {
  std::vector<Cand> out; std::set<std::tuple<int,int,int,int,int,int,int,int,int>> seen;
  auto key=[](const Cfg& c){ return std::make_tuple(c.id,c.tile,c.stages,c.splitk,c.red,c.swz,c.custom,c.inner,c.cluster); };
  auto add=[&](const cublasLtMatmulAlgo_t& a, const char* src){
    Cfg c=readCfg(a); if(!seen.insert(key(c)).second) return;
    out.push_back({a,c,src,0});
  };
  // 1) heuristics
  cublasLtMatmulPreference_t pref; LK(cublasLtMatmulPreferenceCreate(&pref));
  size_t ws=WS_BYTES; LK(cublasLtMatmulPreferenceSetAttribute(pref,CUBLASLT_MATMUL_PREF_MAX_WORKSPACE_BYTES,&ws,sizeof ws));
  std::vector<cublasLtMatmulHeuristicResult_t> hr(256); nHeur=0;
  cublasLtMatmulAlgoGetHeuristic(P.lt,P.op,P.la,P.lb,P.ld,P.ld,pref,(int)hr.size(),hr.data(),&nHeur);
  for(int i=0;i<nHeur;i++) if(hr[i].state==CUBLAS_STATUS_SUCCESS) add(hr[i].algo, i==0?"heuristic#0":"heuristic");
  cublasLtMatmulPreferenceDestroy(pref);

  // 2) exhaustive enumeration over the configurable knobs
  std::vector<int> ids(1024); int nIds=0;
  cublasLtMatmulAlgoGetIds(P.lt,P.ct,P.st,P.ab,P.ab,P.dt,P.dt,(int)ids.size(),ids.data(),&nIds);
  const int splits[]={1,2,3,4,5,6,8,10,12,16};
  nChecked=0;
  for(int ii=0;ii<nIds;ii++){
    cublasLtMatmulAlgo_t a;
    if(cublasLtMatmulAlgoInit(P.lt,P.ct,P.st,P.ab,P.ab,P.dt,P.dt,ids[ii],&a)) continue;
    auto tiles=capArray(a,CUBLASLT_ALGO_CAP_TILE_IDS), stages=capArray(a,CUBLASLT_ALGO_CAP_STAGES_IDS);
    int  skSup=capScalar<int32_t>(a,CUBLASLT_ALGO_CAP_SPLITK_SUPPORT);
    uint32_t redMask=capScalar<uint32_t>(a,CUBLASLT_ALGO_CAP_REDUCTION_SCHEME_MASK);
    uint32_t swzMax=capScalar<uint32_t>(a,CUBLASLT_ALGO_CAP_CTA_SWIZZLING_SUPPORT);
    int  cusMax=capScalar<int32_t>(a,CUBLASLT_ALGO_CAP_CUSTOM_OPTION_MAX);
    for(int t:tiles) for(int s:stages) for(int cus=0;cus<=cusMax;cus++) for(uint32_t swz=0;swz<=swzMax;swz++)
    for(int sk:splits){
      if(sk>1 && !skSup) break;
      std::vector<uint32_t> reds;
      if(sk==1) reds.push_back(CUBLASLT_REDUCTION_SCHEME_NONE);
      else for(uint32_t r=1;r<CUBLASLT_REDUCTION_SCHEME_MASK;r<<=1) if(redMask&r) reds.push_back(r);
      for(uint32_t r:reds){
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_TILE_ID,&t,sizeof t);
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_STAGES_ID,&s,sizeof s);
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_CUSTOM_OPTION,&cus,sizeof cus);
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_CTA_SWIZZLING,&swz,sizeof swz);
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_SPLITK_NUM,&sk,sizeof sk);
        cublasLtMatmulAlgoConfigSetAttribute(&a,CUBLASLT_ALGO_CONFIG_REDUCTION_SCHEME,&r,sizeof r);
        cublasLtMatmulHeuristicResult_t res{}; nChecked++;
        if(cublasLtMatmulAlgoCheck(P.lt,P.op,P.la,P.lb,P.ld,P.ld,&a,&res)==0 &&
           res.state==CUBLAS_STATUS_SUCCESS && res.workspaceSize<=WS_BYTES) add(a,"enumerated");
      }
    }
  }
  return out;
}

struct Stats { double thr_ms, gthr_ms, lat_best_ms, lat_avg_ms, graph_best_ms, graph_avg_ms, mhz; };

// One timed burst of `reps` GEMMs; returns ms/GEMM and the SM clock averaged over the burst.
static double burstWithClock(Problem& P, const cublasLtMatmulAlgo_t* a, int reps, double& mhz) {
  static unsigned long long *d0=nullptr,*d1=nullptr; static cudaEvent_t e0,e1;
  static int nsm=0; static int nblk=0;
  if(!d0){ CK(cudaMalloc(&d0,4096)); CK(cudaMalloc(&d1,4096)); CK(cudaEventCreate(&e0)); CK(cudaEventCreate(&e1));
           CK(cudaDeviceGetAttribute(&nsm,cudaDevAttrMultiProcessorCount,0)); nblk=nsm*8; }
  CK(cudaMemset(d0,0,4096)); CK(cudaMemset(d1,0,4096));
  for(int i=0;i<10;i++) P.run(a);
  sm_stamp<<<nblk,32>>>(d0); CK(cudaEventRecord(e0));
  for(int i=0;i<reps;i++) P.run(a);
  CK(cudaEventRecord(e1)); sm_stamp<<<nblk,32>>>(d1); CK(cudaDeviceSynchronize());
  float t; CK(cudaEventElapsedTime(&t,e0,e1));
  unsigned long long h0[512],h1[512]; CK(cudaMemcpy(h0,d0,4096,cudaMemcpyDeviceToHost)); CK(cudaMemcpy(h1,d1,4096,cudaMemcpyDeviceToHost));
  double sum=0; int n=0;
  for(int i=0;i<nsm;i++) if(h0[2*i+1] && h1[2*i+1] && h1[2*i+1]>h0[2*i+1]){
    sum += 1e3*(double)(h1[2*i]-h0[2*i])/(double)(h1[2*i+1]-h0[2*i+1]); n++; }
  mhz = n ? sum/n : 0;
  return t/reps;
}

// Same methodology as int_gemm.cu, plus a CUDA-graph replay latency (removes cuBLASLt host overhead)
static Stats measure(Problem& P, const cublasLtMatmulAlgo_t* a) {
  Stats s{};
  int IT=200; s.thr_ms=1e30;
  for(int r=0;r<5;r++){ double mhz, ms=burstWithClock(P,a,IT,mhz); if(ms<s.thr_ms){ s.thr_ms=ms; s.mhz=mhz; } }
  double best=1e30,sum=0; int WI=1000;
  for(int i=0;i<WI;i++){ auto t0=std::chrono::high_resolution_clock::now();
    P.run(a); CK(cudaDeviceSynchronize());
    double us=std::chrono::duration<double,std::micro>(std::chrono::high_resolution_clock::now()-t0).count();
    best=std::min(best,us); sum+=us; }
  s.lat_best_ms=best/1e3; s.lat_avg_ms=sum/WI/1e3;
  cudaStream_t st; CK(cudaStreamCreateWithFlags(&st,cudaStreamNonBlocking));
  cudaGraph_t g; cudaGraphExec_t ge;
  CK(cudaStreamBeginCapture(st,cudaStreamCaptureModeThreadLocal)); LK(P.run(a,st)); CK(cudaStreamEndCapture(st,&g));
  CK(cudaGraphInstantiate(&ge,g,0)); CK(cudaGraphLaunch(ge,st)); CK(cudaStreamSynchronize(st));
  best=1e30; sum=0;
  for(int i=0;i<WI;i++){ auto t0=std::chrono::high_resolution_clock::now();
    CK(cudaGraphLaunch(ge,st)); CK(cudaStreamSynchronize(st));
    double us=std::chrono::duration<double,std::micro>(std::chrono::high_resolution_clock::now()-t0).count();
    best=std::min(best,us); sum+=us; }
  s.graph_best_ms=best/1e3; s.graph_avg_ms=sum/WI/1e3;
  cudaGraphExecDestroy(ge); cudaGraphDestroy(g);
  // THROUGHPUT without host launch overhead: the same 200 back-to-back GEMMs captured in one graph
  CK(cudaStreamBeginCapture(st,cudaStreamCaptureModeThreadLocal));
  for(int i=0;i<IT;i++) LK(P.run(a,st));
  CK(cudaStreamEndCapture(st,&g)); CK(cudaGraphInstantiate(&ge,g,0));
  CK(cudaGraphLaunch(ge,st)); CK(cudaStreamSynchronize(st));
  cudaEvent_t e0,e1; CK(cudaEventCreate(&e0)); CK(cudaEventCreate(&e1)); s.gthr_ms=1e30;
  for(int r=0;r<5;r++){ CK(cudaEventRecord(e0,st)); CK(cudaGraphLaunch(ge,st)); CK(cudaEventRecord(e1,st));
    CK(cudaEventSynchronize(e1)); float t; CK(cudaEventElapsedTime(&t,e0,e1)); s.gthr_ms=std::min(s.gthr_ms,(double)t/IT); }
  cudaEventDestroy(e0); cudaEventDestroy(e1);
  cudaGraphExecDestroy(ge); cudaGraphDestroy(g); cudaStreamDestroy(st);
  return s;
}

static int bench(const char* which, int M,int N,int K) {
  bool fp8 = !strcmp(which,"fp8"), i8 = !strcmp(which,"int8");
  Problem P{}; P.name = fp8 ? "FP8 (e4m3)" : i8 ? "INT8" : "BF16";
  P.ab = fp8 ? CUDA_R_8F_E4M3 : i8 ? CUDA_R_8I : CUDA_R_16BF;
  P.dt = i8 ? CUDA_R_32I : CUDA_R_16BF;
  P.ct = i8 ? CUBLAS_COMPUTE_32I : CUBLAS_COMPUTE_32F; P.st = i8 ? CUDA_R_32I : CUDA_R_32F;
  P.M=M; P.N=N; P.K=K;
  size_t eb = (fp8||i8) ? 1 : 2, db = i8 ? 4 : 2;     // input / output bytes per element
  const char* unit = i8 ? "TOP/s" : "TFLOP/s";
  LK(cublasLtCreate(&P.lt));
  CK(cudaMalloc(&P.A,(size_t)M*K*eb)); CK(cudaMalloc(&P.B,(size_t)K*N*eb));
  CK(cudaMalloc(&P.D,(size_t)M*N*db)); CK(cudaMalloc(&P.ws,WS_BYTES));

  // random inputs: BF16/FP8 in [-1,1], quantized on the host so the CPU reference sees the exact
  // values; INT8 uniform over [-128,127]
  std::mt19937 rng(1234); std::uniform_real_distribution<float> U(-1.f,1.f); std::uniform_int_distribution<int> UI(-128,127);
  std::vector<float> hA((size_t)M*K), hB((size_t)K*N);   // hA[m*K+k], hB[n*K+k] (K-major)
  std::vector<uint8_t> rawA((size_t)M*K*eb), rawB((size_t)K*N*eb);
  auto fill=[&](std::vector<float>& f, std::vector<uint8_t>& raw){
    for(size_t i=0;i<f.size();i++){
      if(i8)  { int8_t q=(int8_t)UI(rng); f[i]=q; memcpy(&raw[i],&q,1); continue; }
      float v=U(rng);
      if(fp8){ __nv_fp8_e4m3 q(v); f[i]=float(q); memcpy(&raw[i],&q,1); }
      else   { __nv_bfloat16 q=__float2bfloat16(v); f[i]=__bfloat162float(q); memcpy(&raw[2*i],&q,2); } } };
  fill(hA,rawA); fill(hB,rawB);
  CK(cudaMemcpy(P.A,rawA.data(),rawA.size(),cudaMemcpyHostToDevice));
  CK(cudaMemcpy(P.B,rawB.data(),rawB.size(),cudaMemcpyHostToDevice));

  LK(cublasLtMatmulDescCreate(&P.op,P.ct,P.st));
  cublasOperation_t tA=CUBLAS_OP_T,tB=CUBLAS_OP_N;
  LK(cublasLtMatmulDescSetAttribute(P.op,CUBLASLT_MATMUL_DESC_TRANSA,&tA,sizeof tA));
  LK(cublasLtMatmulDescSetAttribute(P.op,CUBLASLT_MATMUL_DESC_TRANSB,&tB,sizeof tB));
  LK(cublasLtMatrixLayoutCreate(&P.la,P.ab,K,M,K));          // stored [K,M] col-major -> op(A)=[M,K]
  LK(cublasLtMatrixLayoutCreate(&P.lb,P.ab,K,N,K));          // stored [K,N] col-major
  LK(cublasLtMatrixLayoutCreate(&P.ld,P.dt,M,N,M));         // D [M,N] col-major, BF16 (INT32 for INT8)

  double ops=2.0*M*N*K;
  VP("\n=== %s GEMM %dx%dx%d (tensor cores, TN, %s; data resident) ===\n",P.name,M,N,K,
     i8?"INT32 accumulate, INT32 out":"FP32 accumulate, BF16 out");
  auto t0=std::chrono::steady_clock::now();
  int nHeur=0,nChecked=0; auto cands=collect(P,nHeur,nChecked);
  VP("search: %d heuristic algos, %d enumerated configs checked, %zu unique valid candidates\n",
         nHeur,nChecked,cands.size());
  if(cands.empty()){ printf("%s GEMM: no valid algorithm\n",P.name); return 1; }

  // Thor's GPU governor (nvhost_podgov) ramps clocks up from idle: keep the GPU busy ~1.5 s first,
  // otherwise the screening below runs at low clock and can rank candidates wrongly.
  { auto w0=std::chrono::steady_clock::now();
    while(std::chrono::duration<double>(std::chrono::steady_clock::now()-w0).count()<1.5) timeBackToBack(P,&cands[0].algo,0,200); }

  // screen every candidate, then re-time the 10 best in interleaved rounds (clock drift hits all equally)
  std::vector<Cand> ok;
  for(auto& c:cands){ c.ms=timeBackToBack(P,&c.algo,2,10); if(c.ms>0) ok.push_back(c); }
  cudaGetLastError();
  std::sort(ok.begin(),ok.end(),[](const Cand&a,const Cand&b){return a.ms<b.ms;});
  int top=std::min<int>(10,(int)ok.size());
  for(int i=0;i<top;i++) ok[i].ms=1e30;
  for(int r=0;r<5;r++) for(int i=0;i<top;i++) ok[i].ms=std::min(ok[i].ms,timeBackToBack(P,&ok[i].algo,5,100));
  std::sort(ok.begin(),ok.begin()+top,[](const Cand&a,const Cand&b){return a.ms<b.ms;});
  double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
  VP("timed %zu runnable candidates in %.1f s; top 5:\n",ok.size(),secs);
  for(int i=0;i<std::min(5,top);i++)
    VP("  %d. %.4f ms  %6.1f %s  [%s] %s\n",i+1,ok[i].ms,ops/(ok[i].ms*1e-3)/1e12,unit,ok[i].src.c_str(),cfgStr(ok[i].cfg).c_str());

  // correctness: sampled entries vs FP64 CPU reference on the quantized inputs (INT8 must match exactly: |sum| <= K*128*128
  // fits in int32 and in a double's mantissa). The fastest kernel that passes is used; the samples are the same for every kernel.
  std::vector<std::pair<int,int>> samples(4096); for(auto& mn:samples){ mn.first=rng()%M; mn.second=rng()%N; }
  std::vector<double> refs(samples.size());
  for(size_t s=0;s<samples.size();s++){ double ref=0; int m=samples[s].first, n=samples[s].second;
    for(int k=0;k<K;k++) ref+=(double)hA[(size_t)m*K+k]*hB[(size_t)n*K+k];
    refs[s]=ref; }
  std::vector<uint8_t> hD((size_t)M*N*db);
  auto outAt=[&](size_t i)->double{
    if(i8){ int32_t x; memcpy(&x,&hD[4*i],4); return x; }
    __nv_bfloat16 x; memcpy(&x,&hD[2*i],2); return __bfloat162float(x); };
  int w=-1;
  for(int c=0;c<(int)ok.size() && w<0;c++){
    CK(cudaMemset(P.D,0,hD.size()));                       // judge each candidate on its own output
    LK(P.run(&ok[c].algo)); CK(cudaDeviceSynchronize());
    CK(cudaMemcpy(hD.data(),P.D,hD.size(),cudaMemcpyDeviceToHost));
    double maxErr=0,maxRef=0; int bad=0;
    for(size_t s=0;s<samples.size();s++){
      double ref=refs[s], got=outAt((size_t)samples[s].second*M+samples[s].first), err=fabs(got-ref);
      maxErr=std::max(maxErr,err); maxRef=std::max(maxRef,fabs(ref));
      if(i8 ? err!=0 : err > 1e-2*fabs(ref)+2e-2) bad++; }
    if(g_verbose || bad) printf("check of candidate %d: 4096 sampled outputs, max |err| %.3g (max |ref| %.3g), %d out of tolerance -> %s\n",
           c+1,maxErr,maxRef,bad,bad?"FAIL":"PASS");
    if(!bad) w=c;
  }
  if(w<0){ printf("%s GEMM: no kernel passes the accuracy check\n",P.name); return 1; }

  // default (untuned) = heuristic #0; tuned = search winner
  const Cand* def=nullptr; for(auto& c:cands) if(c.src=="heuristic#0") def=&c;
  auto report=[&](const char* tag,const Cand& c){
    Stats s=measure(P,&c.algo);
    printf("%s %s\n",tag,cfgStr(c.cfg).c_str());
    printf("  THROUGHPUT: %.4f ms/GEMM  ->  %.1f %s   (avg SM clock %.0f MHz)\n",s.thr_ms,ops/(s.thr_ms*1e-3)/1e12,unit,s.mhz);
    printf("  THROUGHPUT (200 GEMMs in one CUDA graph): %.4f ms/GEMM  ->  %.1f %s\n",s.gthr_ms,ops/(s.gthr_ms*1e-3)/1e12,unit);
    printf("  LATENCY (incl launch): best %.4f ms  avg %.4f ms  ->  %.1f %s (best)\n",
           s.lat_best_ms,s.lat_avg_ms,ops/(s.lat_best_ms*1e-3)/1e12,unit);
    printf("  LATENCY (CUDA graph):  best %.4f ms  avg %.4f ms  ->  %.1f %s (best)\n",
           s.graph_best_ms,s.graph_avg_ms,ops/(s.graph_best_ms*1e-3)/1e12,unit);
    return s;
  };
  if(g_verbose){
    Stats sd{}; if(def) sd=report("DEFAULT (heuristic #0):",*def);
    Stats st=report("TUNED   (search winner):",ok[w]);
    if(def) printf("tuning speedup (throughput): %.2fx\n",sd.thr_ms/st.thr_ms);
  }
  // END-TO-END with the tuned kernel; reference output = the checked result above (hD)
  auto r=e2e_measure([&](cudaStream_t strm, void* a, void* b, void* d){
                 void *oa=P.A,*ob=P.B,*od=P.D; P.A=a; P.B=b; P.D=d;
                 cublasStatus_t st=P.run(&ok[w].algo,strm); P.A=oa; P.B=ob; P.D=od; return st==CUBLAS_STATUS_SUCCESS; },
             rawA.data(),rawA.size(), rawB.data(),rawB.size(), hD.size(), hD.data());
  if(g_verbose) e2e_print_all(r,ops,unit,1e12,rawA.size()+rawB.size(),hD.size());
  int k=e2e_final_kind(r);
  int rc=0;
  if(!r[k].correct){ printf("%s GEMM: end-to-end output mismatch\n",P.name); rc=1; }
  else printf("%-5s GEMM %dx%dx%d: %.4f ms end-to-end  (%.1f %s)\n",fp8?"FP8":i8?"INT8":"BF16",M,N,K,r[k].med,ops/(r[k].med*1e-3)/1e12,unit);

  cudaFree(P.A); cudaFree(P.B); cudaFree(P.D); cudaFree(P.ws);
  cublasLtMatrixLayoutDestroy(P.la); cublasLtMatrixLayoutDestroy(P.lb); cublasLtMatrixLayoutDestroy(P.ld);
  cublasLtMatmulDescDestroy(P.op); cublasLtDestroy(P.lt);
  return rc;
}

int main(int argc,char**argv){
  std::vector<char*> a; for(int i=1;i<argc;i++){ if(!strcmp(argv[i],"-v")) g_verbose=true; else a.push_back(argv[i]); }
  const char* which = a.size()>0 ? a[0] : "all";
  int M=1200,N=1200,K=1200;
  if(a.size()>1) M=N=K=atoi(a[1]);
  if(a.size()>3){ N=atoi(a[2]); K=atoi(a[3]); }
  cudaDeviceProp p{}; CK(cudaGetDeviceProperties(&p,0));
  int ver=0; cudaRuntimeGetVersion(&ver);
  VP("Device: %s  sm_%d%d  %d SMs  CUDA runtime %d  cuBLASLt %zu\n",p.name,p.major,p.minor,
         p.multiProcessorCount,ver,cublasLtGetVersion());
  bool all=!strcmp(which,"all");
  if(!all && strcmp(which,"bf16") && strcmp(which,"fp8") && strcmp(which,"int8")){
    fprintf(stderr,"usage: %s [-v] [bf16|fp8|int8|all] [M [N K]]\n",argv[0]); return 2; }
  int rc=0;
  if(all||!strcmp(which,"bf16")) rc|=bench("bf16",M,N,K);
  // FP8 tensor cores need sm_89 or newer (e.g. not on an RTX 3090)
  if((all||!strcmp(which,"fp8")) && p.major*10+p.minor<89) printf("FP8   GEMM: skipped, needs sm_89 or newer (this GPU is sm_%d%d)\n",p.major,p.minor);
  else if(all||!strcmp(which,"fp8"))  rc|=bench("fp8",M,N,K);
  if(all||!strcmp(which,"int8")) rc|=bench("int8",M,N,K);
  return rc;
}

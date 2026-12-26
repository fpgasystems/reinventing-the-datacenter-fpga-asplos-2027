NVCC  ?= /usr/local/cuda-13.2/bin/nvcc
FLAGS ?= -O3 -std=c++17 -arch=sm_110

all: int_gemm lt_gemm

int_gemm: int_gemm.cu e2e.h
	$(NVCC) $(FLAGS) $< -o $@

lt_gemm: lt_gemm.cu e2e.h
	$(NVCC) $(FLAGS) $< -lcublasLt -o $@

clean:
	rm -f int_gemm lt_gemm i32gemm

.PHONY: all clean

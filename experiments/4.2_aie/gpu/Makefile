# SM: compute capability of the GPU, 110 = Jetson Thor (e.g. 89 for an L4, 86 for an RTX 3090)
NVCC  ?= nvcc
SM    ?= 110
FLAGS ?= -O3 -std=c++17 -arch=sm_$(SM)

all: int_gemm lt_gemm swpm

int_gemm: int_gemm.cu e2e.h
	$(NVCC) $(FLAGS) $< -o $@

lt_gemm: lt_gemm.cu e2e.h
	$(NVCC) $(FLAGS) $< -lcublasLt -o $@

swpm: swpm.cu
	$(NVCC) $(FLAGS) -lineinfo $< -o $@

clean:
	rm -f int_gemm lt_gemm swpm

.PHONY: all clean

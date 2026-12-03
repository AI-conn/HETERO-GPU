CXX ?= g++
NVCC ?= nvcc
HIPCC ?= hipcc
CUDA_FLAGS ?=
HIP_FLAGS ?=
.PHONY: all cuda hip mock test clean
all: build/hetero
build/hetero: src/main.cpp include/hetero.h
	mkdir -p build/plugins
	$(CXX) -std=c++17 -O2 -Wall -Wextra -pthread -Iinclude $< -ldl -o $@
cuda:
	mkdir -p build/plugins
	$(NVCC) -x cu -std=c++17 -O2 -shared -Xcompiler -fPIC -Iinclude $(CUDA_FLAGS) backends/gpu.cpp -o build/plugins/libhg_cuda.so
hip:
	mkdir -p build/plugins
	$(HIPCC) -x hip -std=c++17 -O2 -shared -fPIC -DHG_HIP -Iinclude $(HIP_FLAGS) backends/gpu.cpp -o build/plugins/libhg_hip.so
mock:
	mkdir -p build/plugins
	$(CXX) -std=c++17 -O2 -shared -fPIC -Iinclude backends/mock.cpp -o build/plugins/libhg_mock.so
test: all mock
	bash tests/test.sh
clean:
	rm -rf build

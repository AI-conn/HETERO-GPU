# HETERO-GPU | v0.1 engineering prototype

Linux heterogeneous compute coordinator for AMD HIP and NVIDIA CUDA. MSI is a board manufacturer, detected by PCI subsystem vendor 0x1462; it is not a compute backend. This is an independent C++17 project, not a modification to GPU drivers, ARTEX, or a house-language runtime.

## What works in this release
- **Hardware-verified (2026-12-02):** both real adapters compiled and run on a
  GTX 1050 Ti (CUDA 12.0, sm_61) and a Radeon RX 7900 XT (ROCm 7.2, gfx1100).
  `verify-hardware.sh` passed: discovery, per-device exact AXPY with live
  thermals, joint concurrent work from both vendors, and host-staged transfers
  in both directions. See `TEST_RESULTS.txt`.
- Native shared-library adapter ABI (`include/hetero.h`), independent CUDA and HIP build targets; mock backend only when explicitly requested.
- PCI inventory even without vendor SDKs; backend device discovery, live VRAM budget, physical PCI deduplication, MSI detection; Linux hwmon and optional NVIDIA NVML temperature fallback.
- Concurrent per-device host worker threads; dynamic chunk allocation, faster workers naturally claim more chunks; per-device non-blocking GPU streams in native adapter; exact AXPY oracle.
- Each chunk has a conservative VRAM reservation of max(256 MiB, 20% total). The two GPU buffers consume 8 bytes per float element. Live memory is refreshed before dispatch, not reserved globally across other processes.
- Errors quarantine the device for the current run and retry unfinished chunks on surviving devices; no CPU fallback in real mode.
- Host-staged transfer test performs host → source GPU → host staging → destination GPU → host, checks byte equality and reports effective payload rate. This is not a persistent GPU-to-GPU buffer API or measured direct peer bandwidth.
- Optional fail-closed temperature checks (`--require-temp`) and concurrent participation acceptance (`--require-all`). Default thermal threshold 90 C applies to the maximum reported hwmon reading or NVML GPU reading; this is not a complete hardware safety controller.

## Start (no sudo)

```sh
./preflight.sh
make test
```

Use an existing compatible CUDA and ROCm developer toolkit. Do not install or replace drivers automatically. If `nvcc` or `hipcc` is missing, use official vendor installation documentation after matching distro, kernel, GPU, and existing driver versions. A working graphics driver alone does not imply the compiler is present.

```sh
make all
make cuda CUDA_FLAGS='-arch=sm_75' # example only; replace architecture with your GPU's actual compute capability
make hip HIP_FLAGS='--offload-arch=gfx1100' # example for RX 7900 XT
./build/hetero discover
./verify-hardware.sh
```

For GTX 1050 Ti (Pascal / sm_61), use a compatible CUDA 12.x toolkit, e.g. CUDA 12.9, not CUDA 13's compiler; specify `make cuda CUDA_FLAGS='-arch=sm_61'`. If multiple NVIDIA architectures are present, provide matching `-gencode` flags for each; likewise pass all required HIP offload architectures. Match AMD support matrix before building. Set `NVCC=/path/to/nvcc` and `HIPCC=/path/to/hipcc` if not on PATH. `make cuda` and `make hip` are independent. No root is required for normal builds. GPU access must already be authorized by Linux device permissions. Do not run workloads on a GPU assigned to a VM via VFIO without intentionally returning it to the host.

## Operations

```sh
./build/hetero discover
./build/hetero self-test --device hip:0 --require-temp --max-temp 85
./build/hetero self-test --device cuda:0 --require-temp --max-temp 85
./build/hetero bench --elements 16777216 --chunk 262144 --require-all --require-temp --max-temp 85
./build/hetero transfer --from hip:0 --to cuda:0 --mib 16 --require-temp --max-temp 85
```

Actual device IDs come from `discover`; do not assume the examples match your computer. `--require-all` fails if a selected device did no work or was quarantined. The default run may continue on one healthy GPU after a failure, so read per-device counts. `--require-temp` blocks when temperature is unavailable; otherwise absent sensors are explicitly allowed. Temperature is sampled before chunks, not continuously; use vendor protections and monitor hotspot/VRAM separately. Do not stress a card with known cooling problems. `--mock` is only a test mode and never uses real GPU devices.

## API / integration

The ABI is a vendor plugin contract, not a client inference API. `hg_get_api()` returns a versioned dispatch table. Methods: `count`, `info`, `axpy`, `roundtrip`. Use the CLI for the included workload. A downstream application must add its workload kernels to the adapter ABI or implement a separate serving/inference bridge; existing ARTEX, Ollama, PyTorch, llama.cpp, etc. do not automatically use HETERO-GPU. No LLM tensor splitting, shared VRAM allocator, model server, or direct mixed-vendor peer-to-peer transfer is implemented. For llama.cpp, evaluate its native mixed-device backend or Vulkan on your exact hardware before implementing a custom inference bridge. Benchmark throughput versus single fastest GPU, including transfer overhead.

## Acceptance and next engineering milestone

1. Run preflight and compile both adapters on real hardware.
2. Run `verify-hardware.sh`, confirm independent exact compute and all-device participation, and compare both-direction host-staged transfers. Run single-device and joint benchmarks with matched total work and settings. Repeat after reaching thermal steady state.
3. Extend ABI to persistent device buffers, bounded host staging pools, async events, measured transfer topology and application-specific kernels. Only enable peer transfers if supported and correctness-checked; cross-vendor P2P is not assumed.
4. For production, separate backend workers into processes with watchdog/restart, cooperative cancellation, telemetry service, multi-process VRAM admission control and independently validated end-to-end model benchmarks. Current in-process recovery handles returned errors, not driver hangs, resets or process crashes.

## References
- AMD ROCm Linux hardware support: https://rocm.docs.amd.com/projects/install-on-linux/en/docs-7.2.2/reference/system-requirements.html
- HIP memory transfer semantics: https://rocm.docs.amd.com/projects/HIP/en/latest/doxygen/html/group___memory.html
- CUDA architecture transition: https://developer.nvidia.com/blog/?p=102958
- llama.cpp multi-GPU guide: https://github.com/ggml-org/llama.cpp/blob/master/docs/multi-gpu.md

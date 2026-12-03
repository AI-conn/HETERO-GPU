# Build status — 2026-12-02 (hardware-accepted release)

## Verified on real hardware

Reference machine: single Linux host, mixed vendors, toolchains
CUDA 12.0 (`nvcc V12.0.140`) and ROCm 7.2 (`hipcc 7.2.53211`).

| Check | Result |
|-------|--------|
| Core C++17 build (`make all`) | PASS |
| Mock plugin build (`make mock`) | PASS |
| CUDA adapter build (`make cuda -arch=sm_61`) | PASS |
| HIP adapter build (`make hip --offload-arch=gfx1100`) | PASS |
| PCI inventory + backend discovery | PASS — both GPUs enumerated, no SDK required |
| MSI board detection | PASS — `board=MSI` on the NVIDIA card (subsystem vendor 0x1462) |
| Live VRAM budget per device | PASS — free memory queried on both backends |
| Temperature telemetry | PASS — NVIDIA NVML and AMD hwmon both reporting |
| Per-device exact AXPY self-tests (`--require-temp`) | PASS on `cuda:0` and `hip:0` |
| Joint concurrent bench (`--require-all`, 16,777,216 elements, 262,144 chunk) | PASS — both devices participated |
| Host-staged transfers, both directions (16 MiB, `--require-temp`) | PASS |

Measured evidence from `./verify-hardware.sh` (acceptance run):

    cuda:0 NVIDIA GeForce GTX 1050 Ti pci=0000:01:00.0 board=MSI   total 4031 MiB   temp 38 C
    hip:0  Radeon RX 7900 XT         pci=0000:04:00.0 board=0x1eae total 20464 MiB temp 72 C
    cuda:0 elements=1048579 PASS  5.29e+07 elements/s
    hip:0  elements=1048579 PASS  2.20e+07 elements/s
    joint: cuda:0 11010048 + hip:0 5767168 elements, PASS 2.68e+08 elements/s
    transfer cuda->hip 530 MiB/s, hip->cuda 526 MiB/s (host-staged, four-leg)

## Still not implemented / not claimed

- Direct cross-vendor peer-to-peer transfer (cards are behind different host
  bridges; the transfer test is host-staged by design).
- Unified/shared VRAM allocator across vendors.
- Inference integration: no LLM tensor splitting or model server. For LLM
  serving across mixed vendors, use llama.cpp's native RPC backend
  (`ggml-rpc-server` + `llama-server --rpc`).
- Driver-hang / process-crash isolation (quarantine handles returned errors).

## Build notes

- No root, no driver changes, no downloads performed by this package.
- Pascal (GTX 1050 Ti) needs a CUDA 12.x toolkit; pass `-arch=sm_61`.
- RX 7900 XT (Navi 31) is gfx1100; pass `--offload-arch=gfx1100`.
- Host-stream warnings from the HIP build are upstream macro noise, not defects.
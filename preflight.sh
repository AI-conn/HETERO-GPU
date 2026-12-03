#!/usr/bin/env bash
# Read-only diagnostics: no package installation, no privilege escalation.
set -u
printf '\n== OS / kernel ==\n'; uname -srmo; grep -E '^(NAME|VERSION)=' /etc/os-release
printf '\n== PCI GPU inventory ==\n'; if command -v lspci >/dev/null; then lspci -nnk | grep -A3 -Ei 'VGA|3D controller|display controller' || true; fi
printf '\n== toolchains ==\n'; for t in g++ make nvcc hipcc; do if command -v "$t" >/dev/null; then "$t" --version | head -4; else echo "$t: not found"; fi; done
printf '\n== NVIDIA ==\n'; if command -v nvidia-smi >/dev/null; then nvidia-smi --query-gpu=index,name,pci.bus_id,compute_cap,memory.total,memory.free,temperature.gpu --format=csv || nvidia-smi; fi
printf '\n== AMD ==\n'; if command -v rocminfo >/dev/null; then rocminfo | grep -E 'Name: +gfx|Marketing Name:' || true; fi
printf '\n== device permissions ==\n'; id; ls -ld /dev/kfd /dev/dri/renderD* /dev/nvidia[0-9]* 2>/dev/null || true

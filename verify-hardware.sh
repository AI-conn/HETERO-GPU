#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
# Require live temperature telemetry for real hardware acceptance.
make all
out=$(./build/hetero discover); printf '%s\n' "$out"
mapfile -t devices < <(printf '%s\n' "$out" | awk '/^(cuda|hip):[0-9]+ /{print $1}')
if ((${#devices[@]} < 2)); then echo 'BLOCKED: at least two usable GPU devices required' >&2; exit 2; fi
for d in "${devices[@]}"; do ./build/hetero self-test --device "$d" --require-temp; done
./build/hetero bench --elements 16777216 --chunk 262144 --require-temp --require-all
for a in "${devices[@]}"; do for b in "${devices[@]}"; do if [[ "$a" != "$b" ]]; then ./build/hetero transfer --from "$a" --to "$b" --mib 16 --require-temp; fi; done; done
if [[ " ${devices[*]} " != *" cuda:"* || " ${devices[*]} " != *" hip:"* ]]; then echo 'BLOCKED: both CUDA and HIP required for cross-vendor acceptance' >&2; exit 2; fi
echo 'Hardware checks passed; inspect per-device work counts before claiming concurrent participation.'

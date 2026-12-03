#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
./build/hetero discover --mock
./build/hetero self-test --mock
./build/hetero bench --mock --elements 103 --chunk 7
HG_MOCK_FAIL=1 ./build/hetero self-test --mock
./build/hetero transfer --mock --from mock:0 --to mock:1 --mib 1
if ./build/hetero transfer --mock --from mock:0 --to mock:0 --mib 1; then exit 1; fi
if ./build/hetero bench --mock --elements 0; then exit 1; fi
./build/hetero self-test --mock --device mock:1
if ./build/hetero self-test --mock --require-temp; then exit 1; fi
echo '9/9 total simulated/CLI checks passed'

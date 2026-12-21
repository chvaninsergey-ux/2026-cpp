#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
jobs="${JOBS:-$(nproc)}"

cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DENABLE_SANITIZERS=ON
cmake --build build-asan -j "$jobs"
ctest --test-dir build-asan --output-on-failure

cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_TSAN=ON
cmake --build build-tsan -j "$jobs"
./build-tsan/unit_tests

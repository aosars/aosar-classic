#!/usr/bin/env bash
# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
set -euo pipefail

# Use fresh binaries and profiles so removed tests cannot affect a later run.
run=$(mktemp -d "$1/run.XXXXXXXX")
trap 'rm -rf -- "$run"' EXIT
report="$1/report"
export CC=clang-18

objects=()
for preset in host-debug host-debug-det host-three; do
    build="$run/$preset"
    # Continuous updates preserve counters when Det calls _Exit(70).
    export LLVM_PROFILE_FILE="$run/$preset-%p-%c.profraw"
    cmake --preset "$preset" -B "$build" \
        -DCMAKE_PROJECT_INCLUDE="$PWD/tests/coverage.cmake"
    cmake --build "$build"
    # The three CanTp sweeps and the cross build use separate processes.
    ctest --test-dir "$build" --parallel "${CTEST_PARALLEL_LEVEL:-4}" \
        --output-on-failure --no-tests=error
    for exe in "$build"/tests/{,acceptance/}test_*; do
        if [[ -f "$exe" && -x "$exe" ]]; then
            objects+=(-object "$exe")
        fi
    done
done

llvm-profdata-18 merge -sparse "$run"/*.profraw -o "$run/bsw.profdata"
args=(-instr-profile="$run/bsw.profdata" "${objects[@]}" -sources bsw)
llvm-cov-18 show -format=html -output-dir="$report" -show-branches=count \
    "${args[@]}"
llvm-cov-18 export -format=lcov "${args[@]}" > "$report/bsw.info"
llvm-cov-18 export -summary-only "${args[@]}" > "$report/summary.json"
echo "BSW coverage report saved to $report/index.html"

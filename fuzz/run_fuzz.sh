#!/usr/bin/env bash
# Build and run the libFuzzer harnesses against sanitizer-instrumented solidc.
# Usage: fuzz/run_fuzz.sh [seconds-per-target] [build-dir]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SECONDS_PER_TARGET="${1:-30}"
BUILD_DIR="${2:-$ROOT/build-fuzz}"
CC="${CC:-clang}"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_C_COMPILER="$CC" \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_FLAGS="-O1 -g -fno-omit-frame-pointer" \
    -DBUILD_TESTS=OFF \
    -DBUILD_BENCHMARKS=OFF \
    -DBUILD_EXAMPLES=OFF \
    -DBUILD_FUZZERS=ON

cmake --build "$BUILD_DIR" --target fuzz_csv fuzz_strings fuzz_containers fuzz_filepath

for target in fuzz_csv fuzz_strings fuzz_containers fuzz_filepath; do
    corpus="$BUILD_DIR/corpus/$target"
    mkdir -p "$corpus"
    seed_dir="$ROOT/fuzz/seeds/$target"
    if [ -d "$seed_dir" ]; then
        cp -n "$seed_dir"/* "$corpus"/ 2>/dev/null || true
    fi
    echo "=== $target (max_total_time=${SECONDS_PER_TARGET}s) ==="
    "$BUILD_DIR/fuzz/$target" "$corpus" \
        -max_total_time="$SECONDS_PER_TARGET" \
        -max_len=8192 \
        -print_final_stats=1 \
        -artifact_prefix="$BUILD_DIR/corpus/$target/crash-" \
        2>&1 | tee "$BUILD_DIR/$target.log"
done

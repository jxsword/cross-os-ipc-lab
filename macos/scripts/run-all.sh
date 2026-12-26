#!/usr/bin/env bash
# Configure, build, test and scan for IPC leftovers (macOS 版，对齐 ubuntu run-all.sh)。
#   --release   追加 Release 构建 + ctest（独立 build-release 目录）
#   --bench     追加 IPC_LAB_ENABLE_BENCH 构建 + bench 冒烟（独立 build-bench 目录）
#   --sanitize  追加 ASan+UBSan 构建 + ctest（独立 build-sanitize 目录）
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
DO_RELEASE=0
DO_BENCH=0
DO_SANITIZE=0
for arg in "$@"; do
    case "$arg" in
        --release) DO_RELEASE=1 ;;
        --bench) DO_BENCH=1 ;;
        --sanitize) DO_SANITIZE=1 ;;
        *) echo "usage: run-all.sh [--release] [--bench] [--sanitize]"; exit 2 ;;
    esac
done

echo "=== Configure Debug ==="
cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Debug -DIPC_LAB_ENABLE_BENCH=ON
echo "=== Build Debug ==="
cmake --build "$ROOT/build" -j
echo "=== CTest Debug ==="
ctest --test-dir "$ROOT/build" --output-on-failure

if ((DO_RELEASE)); then
    echo "=== Configure Release ==="
    cmake -S "$ROOT" -B "$ROOT/build-release" -DCMAKE_BUILD_TYPE=Release -DIPC_LAB_ENABLE_BENCH=ON
    echo "=== Build Release ==="
    cmake --build "$ROOT/build-release" -j
    echo "=== CTest Release ==="
    ctest --test-dir "$ROOT/build-release" --output-on-failure
fi

if ((DO_BENCH)); then
    echo "=== Benchmarks (S2 M16, opt-in) ==="
    ctest --test-dir "$ROOT/build" -L bench --output-on-failure
    "$ROOT/build/apps/ipc_bench"
fi

if ((DO_SANITIZE)); then
    echo "=== Configure ASan+UBSan ==="
    cmake -S "$ROOT" -B "$ROOT/build-sanitize" -DCMAKE_BUILD_TYPE=Debug \
        -DIPC_LAB_SANITIZE=address,undefined -DIPC_LAB_ENABLE_BENCH=ON
    echo "=== Build ASan+UBSan ==="
    cmake --build "$ROOT/build-sanitize" -j
    echo "=== CTest ASan+UBSan ==="
    ctest --test-dir "$ROOT/build-sanitize" --output-on-failure
fi

echo "run-all: done."

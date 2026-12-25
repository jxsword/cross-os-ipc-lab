#!/usr/bin/env bash
# Configure, build, test and scan for IPC leftovers.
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
cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Debug
echo "=== Build Debug ==="
cmake --build "$ROOT/build" -j
echo "=== CTest Debug ==="
ctest --test-dir "$ROOT/build" --output-on-failure

if ((DO_RELEASE)); then
    echo "=== Configure Release ==="
    cmake -S "$ROOT" -B "$ROOT/build-release" -DCMAKE_BUILD_TYPE=Release
    echo "=== Build Release ==="
    cmake --build "$ROOT/build-release" -j
    echo "=== CTest Release ==="
    ctest --test-dir "$ROOT/build-release" --output-on-failure
fi

if ((DO_BENCH)); then
    echo "=== Benchmarks (S8-3, opt-in) ==="
    cmake -S "$ROOT" -B "$ROOT/build-bench" -DCMAKE_BUILD_TYPE=Release -DIPC_LAB_ENABLE_BENCH=ON
    cmake --build "$ROOT/build-bench" -j
    ctest --test-dir "$ROOT/build-bench" -L benchmark --output-on-failure
fi

if ((DO_SANITIZE)); then
    echo "=== Sanitizer validation (S8-5, ASan+UBSan) ==="
    cmake -S "$ROOT" -B "$ROOT/build-sanitize" -DCMAKE_BUILD_TYPE=Debug \
        -DIPC_LAB_SANITIZE=address,undefined
    cmake --build "$ROOT/build-sanitize" -j
    ctest --test-dir "$ROOT/build-sanitize" --output-on-failure
fi

echo "=== Pure C check ==="
bash "$SCRIPT_DIR/check-pure-c.sh"

echo "=== Residue scan ==="
LEFT=0
for pattern in /tmp/ipc-lab-* /dev/shm/ipc_lab_* /dev/mqueue/ipc_lab_*; do
    shopt -s nullglob
    matches=( $pattern )
    shopt -u nullglob
    if ((${#matches[@]} > 0)); then
        echo "[RESIDUE] ${pattern}: ${matches[*]}"
        LEFT=1
    fi
done
if ipcs -a | grep -q 'ipc_lab_'; then
    echo "[RESIDUE] SysV IPC objects containing ipc_lab_"
    LEFT=1
fi
if ((LEFT == 0)); then
    echo "[PASS] 无 ipc-lab-* / ipc_lab_* 残留"
else
    echo "[FAIL] 发现残留对象"
    exit 1
fi

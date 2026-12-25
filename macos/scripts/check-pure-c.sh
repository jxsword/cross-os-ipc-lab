#!/usr/bin/env bash
# Pure C17 / no-third-party-dependency compliance scan for macos/.
# 移植自 ubuntu/scripts/check-pure-c.sh（PLAN §6）。
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
STATUS=0

fail() { echo "[FAIL] $*"; STATUS=1; }
pass() { echo "[PASS] $*"; }

# Collect source tree excluding build output.（while-read 收集，兼容无 mapfile 的旧 bash）
FILES=()
while IFS= read -r f; do
    FILES+=("$f")
done < <(find "$ROOT" \( -name build -o -name 'build-*' -o -name 'build_*' \) -prune -o -type f -print)

# 1. No C++ source or header files.
CPLUSPLUS=()
for f in "${FILES[@]}"; do
    case "$f" in
        *.cpp|*.cc|*.cxx|*.hpp|*.hh|*.C|*.H) CPLUSPLUS+=("$f") ;;
    esac
done
if ((${#CPLUSPLUS[@]} > 0)); then
    fail "发现 C++ 文件: ${CPLUSPLUS[*]}"
else
    pass "无 C++ 源文件/头文件"
fi

# 2. CMake must enable only C, never CXX.
if grep -RInE 'enable_language\(CXX\)|LANGUAGES +[A-Za-z0-9_ ]*CXX|project\([^)]*CXX' \
        "$ROOT/CMakeLists.txt" "$ROOT/cmake" 2>/dev/null; then
    fail "CMake 启用了 CXX"
else
    pass "CMake 仅启用 C"
fi

# 3. C17 + _DARWIN_C_SOURCE + AppleClang gate.
if ! grep -q 'LANGUAGES C)' "$ROOT/CMakeLists.txt"; then
    fail "顶层 project() 未限定 LANGUAGES C"
else
    pass "顶层 project() 限定 LANGUAGES C"
fi
if ! grep -q 'CMAKE_C_STANDARD 17' "$ROOT/CMakeLists.txt"; then
    fail "未设置 CMAKE_C_STANDARD 17"
else
    pass "CMAKE_C_STANDARD 17"
fi
if ! grep -q '_DARWIN_C_SOURCE' "$ROOT/cmake/compiler_checks.cmake"; then
    fail "未定义 _DARWIN_C_SOURCE"
else
    pass "_DARWIN_C_SOURCE 已定义"
fi
if ! grep -q 'CMAKE_C_COMPILER_ID STREQUAL "AppleClang"' "$ROOT/cmake/compiler_checks.cmake"; then
    fail "缺少 AppleClang 编译器闸门"
else
    pass "AppleClang 编译器闸门"
fi

# 4. Link targets: only local ipc_* libraries and system whitelist.
#    白名单：ipc_* / test_* / 关键字 / c / pthread / -framework <CoreFoundation|...> / 生成器表达式。
BAD_LINK=()
while IFS= read -r args; do
    [[ -z "$args" ]] && continue
    args="${args//\"/}" # 剥掉 CMake 引号，避免 token 粘连
    tokens=($args)
    i=0
    while [[ $i -lt ${#tokens[@]} ]]; do
        tok="${tokens[$i]}"
        case "$tok" in
            PRIVATE|PUBLIC|INTERFACE|\$\{name\}|\$\{target\}|\$\{ARGN\}|\$\{ARG_LIBS\}|c|pthread|ipc_*|test_*|ipc_demo) i=$((i+1)); continue ;;
            \$*|\<*) i=$((i+1)); continue ;; # 生成器表达式/变量引用整体跳过
            -framework) i=$((i+2)); continue ;; # 下一 token 为系统框架名
            *) BAD_LINK+=("$tok"); i=$((i+1)) ;;
        esac
    done
done < <(grep -hE 'target_link_libraries\(' "$ROOT/CMakeLists.txt" "$ROOT/cmake"/*.cmake 2>/dev/null \
        | sed -n 's/.*target_link_libraries(\([^)]*\)).*/\1/p')
if ((${#BAD_LINK[@]} > 0)); then
    fail "链接了白名单外的库: ${BAD_LINK[*]}"
else
    pass "链接目标仅限系统白名单 (c/pthread/-framework 系统框架) 与本地静态库"
fi

# 5. No absolute third-party paths or pkg-config/find_library imports.
if grep -RInE '/(usr|opt)/lib/[^[:space:]]*\.(so|a|la)|cmocka\.h|unity\.h|check\.h|pkg_check_modules|find_library' \
        "$ROOT/CMakeLists.txt" "$ROOT/cmake" "$ROOT/include" "$ROOT/src" "$ROOT/tests" "$ROOT/apps" 2>/dev/null; then
    fail "发现第三方库/头文件引用"
else
    pass "无第三方库/头文件引用"
fi

# 6. No C++ runtime link flags.
if grep -RInE '\-lstdc\+\+|\-lc\+\+' "$ROOT/CMakeLists.txt" "$ROOT/cmake" "$ROOT/scripts" 2>/dev/null; then
    fail "发现 C++ 运行时链接标志"
else
    pass "无 C++ 运行时依赖"
fi

if ((STATUS == 0)); then
    echo "[PASS] check-pure-c: 纯 C17 合规检查通过"
else
    echo "[FAIL] check-pure-c: 合规检查失败"
fi
exit $STATUS

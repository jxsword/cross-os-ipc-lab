cmake_minimum_required(VERSION 3.25)

project(cross_os_ipc_lab_macos LANGUAGES C)

# C17 严格模式；BSD/POSIX API 由 _DARWIN_C_SOURCE 暴露（见 cmake/compiler_checks.cmake）。
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(IPC_LAB_SANITIZE "Enable AddressSanitizer + UndefinedBehaviorSanitizer" OFF)
option(IPC_LAB_ENABLE_BENCH "Enable S2 M16 benchmark targets" OFF)

if(IPC_LAB_SANITIZE)
  # 供测试按守卫 skip（如 test_mig：ASan mach_msg 拦截器与 mig client stub
  # 合并 send+rcv 死锁，CI 实证 run 51902661594；RPC 语义在 Release job 验证）
  add_compile_definitions(IPC_LAB_SANITIZE_ENABLED=1)
endif()

include(CTest)
include(cmake/compiler_checks.cmake)

set(IPC_LAB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(IPC_LAB_TEST_TIMEOUT 60)

# ---------------------------------------------------------------------------
# Helper: register an IPC lab test executable in CTest.
# Usage: ipc_lab_add_test(<name> [TIMEOUT <sec>] [LABELS "a;b"] [SERIAL] SOURCES ... [LIBS ...])
# ---------------------------------------------------------------------------
function(ipc_lab_add_test target)
  cmake_parse_arguments(ARG "SERIAL" "TIMEOUT" "LABELS;SOURCES;LIBS" ${ARGN})
  if(NOT ARG_TIMEOUT)
    set(ARG_TIMEOUT ${IPC_LAB_TEST_TIMEOUT})
  endif()
  add_executable(${target} ${ARG_SOURCES})
  # 机制库均 PUBLIC 链接 ipc_common；显式 LIBS 存在时不再直接链，避免 ld 重复库告警
  if(ARG_LIBS)
    target_link_libraries(${target} PRIVATE ${ARG_LIBS})
  else()
    target_link_libraries(${target} PRIVATE ipc_common)
  endif()
  ipc_lab_apply_c_flags(${target})
  add_test(NAME ${target} COMMAND $<TARGET_FILE:${target}>)
  set_tests_properties(${target} PROPERTIES
    SKIP_RETURN_CODE 77
    TIMEOUT ${ARG_TIMEOUT}
  )
  if(ARG_LABELS)
    set_tests_properties(${target} PROPERTIES LABELS "${ARG_LABELS}")
  endif()
  if(ARG_SERIAL)
    set_tests_properties(${target} PROPERTIES RUN_SERIAL TRUE)
  endif()
endfunction()

# ---------------------------------------------------------------------------
# Common library (S1 M10): error formatting / output / unique names / harness
# ---------------------------------------------------------------------------
add_library(ipc_common STATIC
  src/common/error.c
  src/common/common.c
  src/common/test.c
  src/common/harness.c
)
target_include_directories(ipc_common PUBLIC "${IPC_LAB_ROOT}/include")
ipc_lab_apply_c_flags(ipc_common)

# ---------------------------------------------------------------------------
# S1 步骤1: toolchain / 基础能力 spike
# ---------------------------------------------------------------------------
ipc_lab_add_test(test_toolchain_spike
  TIMEOUT 120
  LABELS "ipc;unit"
  SOURCES tests/test_toolchain_spike.c
)

# ---------------------------------------------------------------------------
# S1 步骤5: 合规与探针（test_common 单元 + check_pure_c 合规扫描）
# ---------------------------------------------------------------------------
ipc_lab_add_test(test_common
  TIMEOUT 30
  LABELS "ipc;unit"
  SOURCES tests/test_common.c
)

add_test(NAME check_pure_c
  COMMAND bash "${IPC_LAB_ROOT}/scripts/check-pure-c.sh"
)
set_tests_properties(check_pure_c PROPERTIES LABELS "unit" TIMEOUT 60)

add_test(NAME probe_sdk_apis
  COMMAND bash "${IPC_LAB_ROOT}/scripts/probe-sdk-apis.sh"
)
set_tests_properties(probe_sdk_apis PROPERTIES LABELS "unit" TIMEOUT 120)

# ---------------------------------------------------------------------------
# S1 步骤2: BSD 批量 (M05 pipe/FIFO、M06 AF_UNIX、M07 SysV SHM+XSI sem、M08 POSIX shm)
# ---------------------------------------------------------------------------
include(cmake/bsd.cmake)

# ---------------------------------------------------------------------------
# S1 步骤3: Mach/kqueue 批量 (M01、M09、M10b 负向探针)
# ---------------------------------------------------------------------------
include(cmake/mach.cmake)
include(cmake/kqueue.cmake)

# ---------------------------------------------------------------------------
# S1 步骤4: CF/XPC 批量 (M03、M04、M02、M01 跨进程补充)
# ---------------------------------------------------------------------------
include(cmake/cf.cmake)
include(cmake/xpc.cmake)

# ---------------------------------------------------------------------------
# S2 步骤8a: M11 MIG + M12 fileport（须先于 demo：demo 以 TARGET ipc_mig
#   判定是否启用 MIG 演示，include 顺序颠倒会使该判定恒假——CI 实证）
# ---------------------------------------------------------------------------
include(cmake/advance.cmake)

# ---------------------------------------------------------------------------
# S2 步骤8c: M14 Apple Events + M15 Pasteboard（demo 链接其目标，须先于 demo）
# ---------------------------------------------------------------------------
include(cmake/apple.cmake)

# ---------------------------------------------------------------------------
# S1 步骤6 + S2: 统一演示（依赖 advance/apple 目标，置于其后）
# ---------------------------------------------------------------------------
include(cmake/demo.cmake)

# ---------------------------------------------------------------------------
# S2 步骤8d: M16 基准（IPC_LAB_ENABLE_BENCH）
# ---------------------------------------------------------------------------
include(cmake/bench.cmake)

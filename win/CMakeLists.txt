cmake_minimum_required(VERSION 3.25)

project(cross_os_ipc_lab_win LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT MSVC)
  message(FATAL_ERROR "This project targets MSVC (Visual Studio 18 2026 / v14.50).")
endif()

include(CTest)
include(cmake/compiler_checks.cmake)
include(cmake/midl.cmake)

set(IPC_LAB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(IPC_LAB_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(IPC_LAB_TEST_TIMEOUT 60)
set(IPC_LAB_UI_TEST_TIMEOUT 120)

include_directories("${IPC_LAB_ROOT}/include" "${IPC_LAB_GENERATED_DIR}")

# ---------------------------------------------------------------------------
# Helper: register an IPC lab test executable in CTest.
# Usage: ipc_lab_add_test(<name> TIMEOUT <sec> LABELS "a;b" [SERIAL] SOURCES ... LIBS ...)
# ---------------------------------------------------------------------------
function(ipc_lab_add_test target)
  cmake_parse_arguments(ARG "SERIAL" "TIMEOUT" "LABELS;SOURCES;LIBS" ${ARGN})
  if(NOT ARG_TIMEOUT)
    set(ARG_TIMEOUT ${IPC_LAB_TEST_TIMEOUT})
  endif()
  add_executable(${target} ${ARG_SOURCES})
  target_link_libraries(${target} PRIVATE ipc_common ${ARG_LIBS})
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
# Common library
# ---------------------------------------------------------------------------
add_library(ipc_common STATIC
  src/common/error.c
  src/common/common.c
  src/common/test.c
  src/common/harness.c
  src/common/elevation.c
)
target_include_directories(ipc_common PUBLIC
  "${IPC_LAB_ROOT}/include"
  "${IPC_LAB_GENERATED_DIR}"
)
target_link_libraries(ipc_common PUBLIC advapi32 shell32 userenv ole32)
ipc_lab_apply_c_flags(ipc_common)

# ---------------------------------------------------------------------------
# Phase 1 smoke / unit test
# ---------------------------------------------------------------------------
ipc_lab_add_test(test_common
  TIMEOUT 30
  LABELS "ipc;unit"
  SOURCES tests/test_common.c
  LIBS ""
)

# ---------------------------------------------------------------------------
# Phase 2: synchronization objects, handle passing, shared memory (M01-M03)
# ---------------------------------------------------------------------------
include(cmake/sync.cmake)

# ---------------------------------------------------------------------------
# Phase 3: pipes, mailslots, IOCP (M04, M05, M11)
# ---------------------------------------------------------------------------
include(cmake/pipes.cmake)

# ---------------------------------------------------------------------------
# Phase 4: sockets and AF_UNIX (M06, M07)
# ---------------------------------------------------------------------------
include(cmake/sockets.cmake)

# ---------------------------------------------------------------------------
# Phase 5: window messages, clipboard, DDE (M08, M09, M10)
# ---------------------------------------------------------------------------
include(cmake/ui.cmake)

# ---------------------------------------------------------------------------
# Phase 6: RPC (M13) and out-of-proc COM LocalServer (M14)
# ---------------------------------------------------------------------------
include(cmake/com.cmake)

# ---------------------------------------------------------------------------
# Phase 7: filesystem/registry exchange, probes, async waits (M12, M15, M16)
# ---------------------------------------------------------------------------
include(cmake/fs.cmake)

# ---------------------------------------------------------------------------
# Phase 8: unified role-based demo
# ---------------------------------------------------------------------------
include(cmake/demo.cmake)

# ---------------------------------------------------------------------------
# Phase 1 toolchain / API feasibility spike
# ---------------------------------------------------------------------------
ipc_lab_add_test(test_toolchain_spike
  TIMEOUT 120
  LABELS "ipc;unit"
  SOURCES tests/test_toolchain_spike.c
  LIBS user32 ws2_32
)

# ---------------------------------------------------------------------------
# M13: MSRPC ncalrpc (MIDL generated stubs)
# ---------------------------------------------------------------------------
include(cmake/rpc.cmake)

# ---------------------------------------------------------------------------
# M14: COM proxy/stub (Phase 1 toolchain gate; Phase 6 adds server/client)
# ---------------------------------------------------------------------------
set(IPC_COM_IDL "${IPC_LAB_ROOT}/src/com/ipc_lab_com.idl")
set(IPC_COM_GEN_DIR "${IPC_LAB_GENERATED_DIR}/com")

ipc_lab_midl_run("${IPC_COM_GEN_DIR}" "${IPC_COM_IDL}"
  HEADER ipc_lab_com.h
  IID ipc_lab_com_i.c
  PROXY ipc_lab_com_p.c
  DLLDATA dlldata.c
)

add_library(ipc_com_proxy SHARED
  "${IPC_COM_GEN_DIR}/ipc_lab_com_i.c"
  "${IPC_COM_GEN_DIR}/ipc_lab_com_p.c"
  "${IPC_COM_GEN_DIR}/dlldata.c"
  src/com/ipc_lab_com_proxy.def
)
set_target_properties(ipc_com_proxy PROPERTIES OUTPUT_NAME "ipc_lab_com_proxy")
target_include_directories(ipc_com_proxy PRIVATE "${IPC_COM_GEN_DIR}")
target_compile_definitions(ipc_com_proxy PRIVATE REGISTER_PROXY_DLL)
target_link_libraries(ipc_com_proxy PRIVATE rpcrt4 ole32 oleaut32 uuid)
ipc_lab_apply_c_flags(ipc_com_proxy)

# ---------------------------------------------------------------------------
# Pure C / no third-party source compliance check (run via scripts/check-pure-c.ps1).
# ---------------------------------------------------------------------------
add_test(NAME check_pure_c
  COMMAND pwsh -NoProfile -File "${IPC_LAB_ROOT}/scripts/check-pure-c.ps1" -Root "${IPC_LAB_ROOT}"
)
set_tests_properties(check_pure_c PROPERTIES LABELS "unit" TIMEOUT 60)

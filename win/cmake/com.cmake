# Phase 6 modules: M13 MSRPC (extended calls + protocol sequences), M14 COM LocalServer.

add_library(ipc_com STATIC
  src/com/com_server.c
  src/com/com_client.c
  src/com/com_guids.c
  "${IPC_LAB_GENERATED_DIR}/com/ipc_lab_com_i.c"
)
target_include_directories(ipc_com
  PUBLIC "${IPC_LAB_ROOT}/include"
  PRIVATE "${IPC_LAB_GENERATED_DIR}/com"
)
target_link_libraries(ipc_com PUBLIC ipc_common ole32)
ipc_lab_apply_c_flags(ipc_com)

ipc_lab_add_test(test_com_out_of_proc
  TIMEOUT 120
  LABELS "ipc;com;cross-process"
  SERIAL
  SOURCES tests/test_com_out_of_proc.c
  LIBS ipc_com
)
target_include_directories(test_com_out_of_proc PRIVATE "${IPC_LAB_GENERATED_DIR}/com")

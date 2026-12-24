# Phase 4 modules: M06 Winsock TCP/UDP, M07 AF_UNIX.

add_library(ipc_sockets STATIC
  src/ipc/winsock_ipc.c
  src/ipc/af_unix_ipc.c
)
target_include_directories(ipc_sockets PUBLIC "${IPC_LAB_ROOT}/include")
target_link_libraries(ipc_sockets PUBLIC ipc_common ws2_32)
ipc_lab_apply_c_flags(ipc_sockets)

ipc_lab_add_test(test_winsock_ipc
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_winsock_ipc.c
  LIBS ipc_sockets
)

ipc_lab_add_test(test_af_unix_ipc
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_af_unix_ipc.c
  LIBS ipc_sockets
)

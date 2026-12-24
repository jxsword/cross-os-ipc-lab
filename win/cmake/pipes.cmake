# Phase 3 modules: M04 pipes, M05 mailslots, M11 IOCP.

add_library(ipc_pipes STATIC
  src/ipc/anonymous_pipe.c
  src/ipc/named_pipe.c
  src/ipc/mailslot.c
  src/ipc/iocp_ipc.c
)
target_include_directories(ipc_pipes PUBLIC "${IPC_LAB_ROOT}/include")
target_link_libraries(ipc_pipes PUBLIC ipc_common advapi32)
ipc_lab_apply_c_flags(ipc_pipes)

ipc_lab_add_test(test_anonymous_pipe
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_anonymous_pipe.c
  LIBS ipc_pipes ipc_sync
)

ipc_lab_add_test(test_named_pipe
  TIMEOUT 90
  LABELS "ipc;cross-process"
  SOURCES tests/test_named_pipe.c
  LIBS ipc_pipes ipc_sync
)

ipc_lab_add_test(test_mailslot
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_mailslot.c
  LIBS ipc_pipes
)

ipc_lab_add_test(test_iocp_ipc
  TIMEOUT 90
  LABELS "ipc;cross-process"
  SOURCES tests/test_iocp_ipc.c
  LIBS ipc_pipes
)

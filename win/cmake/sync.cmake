# Phase 2 modules: M01 synchronization objects, M02 handle passing, M03 shared memory.

add_library(ipc_sync STATIC
  src/ipc/sync_objects.c
  src/ipc/handle_passing.c
  src/ipc/shared_memory.c
)
target_include_directories(ipc_sync PUBLIC "${IPC_LAB_ROOT}/include")
target_link_libraries(ipc_sync PUBLIC ipc_common advapi32)
ipc_lab_apply_c_flags(ipc_sync)

ipc_lab_add_test(test_sync_objects
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_sync_objects.c
  LIBS ipc_sync
)

ipc_lab_add_test(test_handle_passing
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_handle_passing.c
  LIBS ipc_sync
)

ipc_lab_add_test(test_shared_memory
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_shared_memory.c
  LIBS ipc_sync
)

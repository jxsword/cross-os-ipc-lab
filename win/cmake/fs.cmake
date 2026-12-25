# Phase 7 modules: M12 filesystem/registry exchange, M15 probes, M16 async waits.

add_library(ipc_fs STATIC
  src/ipc/filesystem_ipc.c
  src/ipc/registry_ipc.c
  src/ipc/probes.c
)
target_include_directories(ipc_fs PUBLIC "${IPC_LAB_ROOT}/include")
target_link_libraries(ipc_fs PUBLIC ipc_common ipc_sync advapi32)
ipc_lab_apply_c_flags(ipc_fs)

ipc_lab_add_test(test_filesystem_ipc
  TIMEOUT 60
  LABELS "ipc;cross-process"
  SOURCES tests/test_filesystem_ipc.c
  LIBS ipc_fs
)

ipc_lab_add_test(test_registry_ipc
  TIMEOUT 60
  LABELS "ipc;registry;cross-process"
  SERIAL
  SOURCES tests/test_registry_ipc.c
  LIBS ipc_fs
)

ipc_lab_add_test(test_probes
  TIMEOUT 60
  LABELS "ipc;probe;unit"
  SOURCES tests/test_probes.c
  LIBS ipc_fs
)

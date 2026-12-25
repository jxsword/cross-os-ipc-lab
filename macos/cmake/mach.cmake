# ---------------------------------------------------------------------------
# S1 步骤3: Mach/kqueue 批量 (M01 mach_msg 全语义)
# ---------------------------------------------------------------------------

add_library(ipc_mach_port STATIC
  src/ipc/mach_port.c
)
target_link_libraries(ipc_mach_port PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_mach_port)

ipc_lab_add_test(test_mach_port
  TIMEOUT 120
  LABELS "ipc;mach"
  SERIAL
  SOURCES tests/test_mach_port.c
  LIBS ipc_mach_port
)

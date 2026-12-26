# ---------------------------------------------------------------------------
# S1 步骤4: XPC + M01 跨进程补充 (M02 XPC C API + launchd)
# ---------------------------------------------------------------------------

# --- M02: XPC C API（xpc_* 在 libSystem，无需显式链接） ---
add_library(ipc_xpc_service STATIC
  src/ipc/xpc_service.c
)
target_link_libraries(ipc_xpc_service PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_xpc_service)

ipc_lab_add_test(test_xpc_service
  TIMEOUT 240
  LABELS "ipc;xpc"
  SERIAL
  SOURCES tests/test_xpc_service.c
  LIBS ipc_xpc_service
)

# --- M13: launchd 生命周期强化（KeepAlive/ThrottleInterval/kickstart -k） ---
ipc_lab_add_test(test_launchd
  TIMEOUT 120
  LABELS "ipc;xpc;launchd"
  SERIAL
  SOURCES tests/test_launchd.c
  LIBS ipc_xpc_service
)

# --- M01 补充: 跨进程 send-right（bootstrap 换位，skip 守卫） ---
ipc_lab_add_test(test_mach_port_cross
  TIMEOUT 60
  LABELS "ipc;mach"
  SERIAL
  SOURCES tests/test_mach_port_cross.c
  LIBS ipc_mach_port
)

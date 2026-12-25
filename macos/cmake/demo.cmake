# ---------------------------------------------------------------------------
# S1 步骤6: 统一演示 (apps/ipc_demo)
# ---------------------------------------------------------------------------
add_executable(ipc_demo
  apps/ipc_demo.c
)
target_link_libraries(ipc_demo PRIVATE
  ipc_common
  ipc_pipe_fifo
  ipc_af_unix
  ipc_sysv_shm
  ipc_posix_shm
  ipc_mach_port
  ipc_kqueue
  ipc_cf_message_port
  ipc_cf_notify
)
ipc_lab_apply_c_flags(ipc_demo)
set_target_properties(ipc_demo PROPERTIES OUTPUT_NAME "ipc_demo")

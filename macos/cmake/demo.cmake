# ---------------------------------------------------------------------------
# S1 步骤6 + S2: 统一演示 (apps/ipc_demo；S2 机制演示随库挂接)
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
  ipc_fileport
  ipc_pasteboard
  ipc_apple_events
)
if(TARGET ipc_mig)
  target_link_libraries(ipc_demo PRIVATE ipc_mig)
  target_compile_definitions(ipc_demo PRIVATE IPC_DEMO_HAS_MIG=1)
endif()
ipc_lab_apply_c_flags(ipc_demo)
set_target_properties(ipc_demo PROPERTIES OUTPUT_NAME "ipc_demo")

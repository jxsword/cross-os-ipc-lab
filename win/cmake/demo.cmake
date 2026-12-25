# Phase 8: unified demo executable.

add_executable(ipc_demo
  apps/ipc_demo.c
)
target_link_libraries(ipc_demo PRIVATE
  ipc_common ipc_sync ipc_pipes ipc_sockets ipc_ui ipc_rpc ipc_fs ws2_32
  user32 ole32
)
ipc_lab_apply_c_flags(ipc_demo)

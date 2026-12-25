# ---------------------------------------------------------------------------
# S1 步骤4: CF 批量 (M03 CFMessagePort/CFMachPort、M04 分布式通知)
# ---------------------------------------------------------------------------

# --- M03: CFMessagePort ---
add_library(ipc_cf_message_port STATIC
  src/ipc/cf_message_port.c
)
target_link_libraries(ipc_cf_message_port PUBLIC ipc_common "-framework CoreFoundation")
ipc_lab_apply_c_flags(ipc_cf_message_port)

ipc_lab_add_test(test_cf_message_port
  LABELS "ipc;cf"
  SOURCES tests/test_cf_message_port.c
  LIBS ipc_cf_message_port
)

# --- M04: 分布式通知 ---
add_library(ipc_cf_notify STATIC
  src/ipc/cf_notify.c
)
target_link_libraries(ipc_cf_notify PUBLIC ipc_common "-framework CoreFoundation")
ipc_lab_apply_c_flags(ipc_cf_notify)

ipc_lab_add_test(test_cf_notify
  LABELS "ipc;cf"
  SOURCES tests/test_cf_notify.c
  LIBS ipc_cf_notify
)

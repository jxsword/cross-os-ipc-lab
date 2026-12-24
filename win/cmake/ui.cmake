# Phase 5 modules: M08 window messages, M09 clipboard, M10 DDE (UI tests).

add_library(ipc_ui STATIC
  src/ipc/window_messages.c
  src/ipc/clipboard_ipc.c
  src/ipc/dde_ipc.c
)
target_include_directories(ipc_ui PUBLIC "${IPC_LAB_ROOT}/include")
target_link_libraries(ipc_ui PUBLIC ipc_common user32 shell32)
ipc_lab_apply_c_flags(ipc_ui)

ipc_lab_add_test(test_window_messages
  TIMEOUT 60
  LABELS "ipc;ui;cross-process"
  SOURCES tests/test_window_messages.c
  LIBS ipc_ui
)

ipc_lab_add_test(test_clipboard_ipc
  TIMEOUT 60
  LABELS "ipc;ui;manual"
  SERIAL
  SOURCES tests/test_clipboard_ipc.c
  LIBS ipc_ui
)

ipc_lab_add_test(test_dde_ipc
  TIMEOUT 120
  LABELS "ipc;ui;cross-process"
  SERIAL
  SOURCES tests/test_dde_ipc.c
  LIBS ipc_ui
)

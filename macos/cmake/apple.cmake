# ---------------------------------------------------------------------------
# S2 步骤8c: M14 Apple Events + M15 Pasteboard（skip 守卫）
# ---------------------------------------------------------------------------

# --- M14: Apple Events（AE 子框架，ApplicationServices 伞） ---
add_library(ipc_apple_events STATIC
  src/advance/apple_events.c
)
target_link_libraries(ipc_apple_events PUBLIC ipc_common)
target_link_libraries(ipc_apple_events PUBLIC "-framework ApplicationServices")
ipc_lab_apply_c_flags(ipc_apple_events)

ipc_lab_add_test(test_apple_events
  TIMEOUT 60
  LABELS "ipc;advance;apple-events"
  SOURCES tests/test_apple_events.c
  LIBS ipc_apple_events
)

# --- M15: Pasteboard（Carbon HIToolbox） ---
add_library(ipc_pasteboard STATIC
  src/advance/pasteboard.c
)
target_link_libraries(ipc_pasteboard PUBLIC ipc_common)
target_link_libraries(ipc_pasteboard PUBLIC "-framework Carbon")
ipc_lab_apply_c_flags(ipc_pasteboard)

ipc_lab_add_test(test_pasteboard
  TIMEOUT 60
  LABELS "ipc;advance;pasteboard"
  SOURCES tests/test_pasteboard.c
  LIBS ipc_pasteboard
)

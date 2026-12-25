# ---------------------------------------------------------------------------
# S1 步骤3: Mach/kqueue 批量 (M09 kqueue 统一事件面 + M10b 负向能力探针)
# ---------------------------------------------------------------------------

add_library(ipc_kqueue STATIC
  src/ipc/kqueue_ipc.c
)
target_link_libraries(ipc_kqueue PUBLIC ipc_common ipc_mach_port)
ipc_lab_apply_c_flags(ipc_kqueue)

ipc_lab_add_test(test_kqueue_ipc
  TIMEOUT 120
  LABELS "ipc;kqueue"
  SOURCES tests/test_kqueue_ipc.c
  LIBS ipc_kqueue ipc_mach_port ipc_af_unix ipc_pipe_fifo
)

# --- M10b: 负向能力探针（固化调研档问题清单中的平台差异事实） ---
add_library(ipc_probes STATIC
  src/ipc/probes.c
)
target_link_libraries(ipc_probes PUBLIC ipc_common ipc_posix_shm)
ipc_lab_apply_c_flags(ipc_probes)

ipc_lab_add_test(test_probes
  LABELS "ipc;unit"
  SOURCES tests/test_probes.c
  LIBS ipc_probes ipc_posix_shm
)

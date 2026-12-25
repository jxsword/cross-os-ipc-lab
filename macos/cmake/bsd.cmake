# ---------------------------------------------------------------------------
# S1 步骤2: BSD 批量 (M05 pipe/FIFO, M06 AF_UNIX, M07 SysV SHM+XSI sem, M08 POSIX shm)
# ---------------------------------------------------------------------------

# --- M05: pipe / FIFO ---
add_library(ipc_pipe_fifo STATIC
  src/ipc/pipe_fifo.c
)
target_link_libraries(ipc_pipe_fifo PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_pipe_fifo)

ipc_lab_add_test(test_pipe_fifo
  LABELS "ipc;bsd"
  SOURCES tests/test_pipe_fifo.c
  LIBS ipc_pipe_fifo
)

# --- M06: AF_UNIX (stream/DGRAM, SCM_RIGHTS, LOCAL_PEERPID/LOCAL_PEERCRED) ---
add_library(ipc_af_unix STATIC
  src/ipc/af_unix_ipc.c
)
target_link_libraries(ipc_af_unix PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_af_unix)

ipc_lab_add_test(test_af_unix_ipc
  LABELS "ipc;bsd"
  SOURCES tests/test_af_unix_ipc.c
  LIBS ipc_af_unix
)

# --- M07: SysV SHM + XSI 信号量 ---
add_library(ipc_sysv_shm STATIC
  src/ipc/sysv_shm.c
)
target_link_libraries(ipc_sysv_shm PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_sysv_shm)

ipc_lab_add_test(test_sysv_shm
  LABELS "ipc;bsd"
  SERIAL
  SOURCES tests/test_sysv_shm.c
  LIBS ipc_sysv_shm
)

# --- M08: POSIX shm + mmap + named sem ---
add_library(ipc_posix_shm STATIC
  src/ipc/posix_shm.c
)
target_link_libraries(ipc_posix_shm PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_posix_shm)

ipc_lab_add_test(test_posix_shm
  LABELS "ipc;bsd"
  SERIAL
  SOURCES tests/test_posix_shm.c
  LIBS ipc_posix_shm
)

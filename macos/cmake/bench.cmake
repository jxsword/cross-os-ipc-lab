# ---------------------------------------------------------------------------
# S2 步骤8d: M16 基准（IPC_LAB_ENABLE_BENCH 门控；--quick 作 CI 冒烟）
# ---------------------------------------------------------------------------

if(IPC_LAB_ENABLE_BENCH)
  add_executable(ipc_bench
    apps/ipc_bench.c
  )
  target_link_libraries(ipc_bench PRIVATE
    ipc_mach_port      # mach pair/simple 收发（PUBLIC 携带 ipc_common）
    ipc_posix_shm      # named sem
  )
  ipc_lab_apply_c_flags(ipc_bench)

  add_test(NAME ipc_bench_smoke
    COMMAND $<TARGET_FILE:ipc_bench> --quick
  )
  set_tests_properties(ipc_bench_smoke PROPERTIES
    TIMEOUT 120
    LABELS "bench;ipc"
    RUN_SERIAL TRUE
  )
else()
  message(STATUS "IPC_LAB_ENABLE_BENCH=OFF — bench targets skipped")
endif()

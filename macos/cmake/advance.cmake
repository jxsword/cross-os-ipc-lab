# ---------------------------------------------------------------------------
# S2 步骤8a: M11 MIG + M12 fileport
# ---------------------------------------------------------------------------

# --- M11: mig 生成桩（Xcode CLT 自带 mig；configure 期生成到 build/mig 并留档分发形态） ---
find_program(IPC_LAB_MIG_EXECUTABLE mig)
if(IPC_LAB_MIG_EXECUTABLE)
  set(IPC_MIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/mig")
  file(MAKE_DIRECTORY "${IPC_MIG_DIR}")
  execute_process(
    COMMAND "${IPC_LAB_MIG_EXECUTABLE}"
            -user "${IPC_MIG_DIR}/ipc_mig_user.c"
            -header "${IPC_MIG_DIR}/ipc_mig_user.h"
            -server "${IPC_MIG_DIR}/ipc_mig_server.c"
            -sheader "${IPC_MIG_DIR}/ipc_mig_server.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/advance/mig/ipc_mig.defs"
    RESULT_VARIABLE IPC_MIG_RC
  )
  if(NOT IPC_MIG_RC EQUAL 0)
    message(FATAL_ERROR "mig 生成失败（rc=${IPC_MIG_RC}）")
  endif()
  # 留档：demux 命名（<subsystem>_server，无前缀）与例程前缀（CI 实证）
  # 注意：CMake regex 中括号是分组符，勿在模式里使用未配对括号（CI 实证 configure 失败）
  file(READ "${IPC_MIG_DIR}/ipc_mig_server.h" IPC_MIG_SERVER_H)
  string(REGEX MATCH "boolean_t [A-Za-z0-9_]+_server" IPC_MIG_DEMUX_DECL "${IPC_MIG_SERVER_H}")
  message(STATUS "[MIG-DEMUX] ${IPC_MIG_DEMUX_DECL}")
  add_library(ipc_mig STATIC
    "${IPC_MIG_DIR}/ipc_mig_user.c"
    "${IPC_MIG_DIR}/ipc_mig_server.c"
    src/advance/mig/ipc_mig_server_impl.c
  )
  target_include_directories(ipc_mig PUBLIC "${IPC_MIG_DIR}")
  # PUBLIC 链 ipc_mach_port：测试/demo 经单主库即获得 mach 辅助符号，
  # 避免测试 LIBS 双库导致的 ld 重复库告警（CI 实证）
  target_link_libraries(ipc_mig PUBLIC ipc_common ipc_mach_port)
  ipc_lab_apply_c_flags(ipc_mig)

  ipc_lab_add_test(test_mig
    TIMEOUT 60
    LABELS "ipc;advance;mig"
    SERIAL
    SOURCES tests/test_mig.c
    LIBS ipc_mig
  )
else()
  message(STATUS "mig not found — M11 targets skipped")
endif()

# --- M12: fileport fd↔port（<sys/fileport.h> SPI，缺失时 ENOSYS 存根 → 测试 skip） ---
add_library(ipc_fileport STATIC src/advance/fileport.c)
# 同 ipc_mig：PUBLIC 链 mach 辅助库，测试侧单主库链接（消重复库告警）
target_link_libraries(ipc_fileport PUBLIC ipc_common ipc_mach_port)
ipc_lab_apply_c_flags(ipc_fileport)

ipc_lab_add_test(test_fileport
  TIMEOUT 60
  LABELS "ipc;advance;fileport"
  SERIAL
  SOURCES tests/test_fileport.c
  LIBS ipc_fileport
)

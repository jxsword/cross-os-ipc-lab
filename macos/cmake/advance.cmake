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
  # 留档：新式 mig 以 const struct <prefix><subsystem>_subsystem 导出分发（CI 实证），
  # 旧式 boolean_t ..._server() demux 已不生成。打印关键声明供定稿与 RESULTS 留档。
  file(READ "${IPC_MIG_DIR}/ipc_mig_server.h" IPC_MIG_SERVER_H)
  string(REGEX MATCHALL "(extern[^\n]*(subsystem|server)[^\n]*|mig_subsystem_t[^\n]*)" IPC_MIG_DISPATCH_LINES "${IPC_MIG_SERVER_H}")
  foreach(_l ${IPC_MIG_DISPATCH_LINES})
    message(STATUS "[MIG-DISPATCH] ${_l}")
  endforeach()
  add_library(ipc_mig STATIC
    "${IPC_MIG_DIR}/ipc_mig_user.c"
    "${IPC_MIG_DIR}/ipc_mig_server.c"
    src/advance/mig/ipc_mig_server_impl.c
  )
  target_include_directories(ipc_mig PUBLIC "${IPC_MIG_DIR}")
  target_link_libraries(ipc_mig PUBLIC ipc_common)
  ipc_lab_apply_c_flags(ipc_mig)

  # 测试注册待分发形态定稿（本轮 [MIG-DISPATCH] 日志留档后恢复）
  option(IPC_LAB_MIG_TEST "Register test_mig (requires finalized dispatch style)" OFF)
  if(IPC_LAB_MIG_TEST)
    ipc_lab_add_test(test_mig
      TIMEOUT 60
      LABELS "ipc;advance;mig"
      SERIAL
      SOURCES tests/test_mig.c
      LIBS ipc_mig ipc_mach_port
    )
  endif()
else()
  message(STATUS "mig not found — M11 targets skipped")
endif()

# --- M12: fileport fd↔port（<sys/fileport.h> SPI，缺失时 ENOSYS 存根 → 测试 skip） ---
add_library(ipc_fileport STATIC src/advance/fileport.c)
target_link_libraries(ipc_fileport PUBLIC ipc_common)
ipc_lab_apply_c_flags(ipc_fileport)

ipc_lab_add_test(test_fileport
  TIMEOUT 60
  LABELS "ipc;advance;fileport"
  SERIAL
  SOURCES tests/test_fileport.c
  LIBS ipc_fileport ipc_mach_port
)

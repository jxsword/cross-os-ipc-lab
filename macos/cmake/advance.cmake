# ---------------------------------------------------------------------------
# S2 步骤8a: M11 MIG + M12 fileport
# ---------------------------------------------------------------------------

# --- M11: mig 生成桩（Xcode CLT 自带 mig；构建期生成到 build/mig） ---
find_program(IPC_LAB_MIG_EXECUTABLE mig)
if(IPC_LAB_MIG_EXECUTABLE)
  set(IPC_MIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/mig")
  file(MAKE_DIRECTORY "${IPC_MIG_DIR}")
  add_custom_command(
    OUTPUT "${IPC_MIG_DIR}/ipc_mig_user.c"
           "${IPC_MIG_DIR}/ipc_mig_user.h"
           "${IPC_MIG_DIR}/ipc_mig_server.c"
           "${IPC_MIG_DIR}/ipc_mig_server.h"
    COMMAND "${IPC_LAB_MIG_EXECUTABLE}"
            -user "${IPC_MIG_DIR}/ipc_mig_user.c"
            -header "${IPC_MIG_DIR}/ipc_mig_user.h"
            -server "${IPC_MIG_DIR}/ipc_mig_server.c"
            -sheader "${IPC_MIG_DIR}/ipc_mig_server.h"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/advance/mig/ipc_mig.defs"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/advance/mig/ipc_mig.defs"
    COMMENT "mig: generating IPC_MIG stubs"
    VERBATIM
  )
  add_library(ipc_mig STATIC
    "${IPC_MIG_DIR}/ipc_mig_user.c"
    "${IPC_MIG_DIR}/ipc_mig_server.c"
    src/advance/mig/ipc_mig_server_impl.c
  )
  target_include_directories(ipc_mig PUBLIC "${IPC_MIG_DIR}")
  target_link_libraries(ipc_mig PUBLIC ipc_common)
  ipc_lab_apply_c_flags(ipc_mig)

  ipc_lab_add_test(test_mig
    TIMEOUT 60
    LABELS "ipc;advance;mig"
    SERIAL
    SOURCES tests/test_mig.c
    LIBS ipc_mig ipc_mach_port
  )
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

cmake_minimum_required(VERSION 3.20)
project(cross_os_ipc_lab_ubuntu LANGUAGES C)

include(cmake/compiler_checks.cmake)
include(cmake/probes.cmake)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

enable_testing()

set(IPC_LAB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_library(ipc_lab_common STATIC
    src/common/common.c
    src/common/error.c
    src/common/test.c
    src/common/harness.c
    src/common/probes.c
)
target_include_directories(ipc_lab_common PUBLIC "${IPC_LAB_INCLUDE_DIR}")
target_link_libraries(ipc_lab_common PUBLIC Threads::Threads)

function(ipc_lab_add_module id source)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/ipc/${source}")
        message(STATUS "  pending module: ${id} (${source})")
        return()
    endif()
    add_library(ipc_lab_${id} STATIC "src/ipc/${source}")
    target_include_directories(ipc_lab_${id} PUBLIC "${IPC_LAB_INCLUDE_DIR}")
    target_link_libraries(ipc_lab_${id} PUBLIC ipc_lab_common)
endfunction()

function(ipc_lab_add_test name source)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/${source}")
        return()
    endif()
    add_executable(${name} "tests/${source}")
    target_link_libraries(${name} PRIVATE ipc_lab_common ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        SKIP_RETURN_CODE 77
        TIMEOUT 60
        LABELS "ipc;unit"
    )
endfunction()

function(ipc_lab_add_ipc_test name source timeout labels)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/${source}")
        return()
    endif()
    add_executable(${name} "tests/${source}")
    target_link_libraries(${name} PRIVATE ipc_lab_common ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        SKIP_RETURN_CODE 77
        TIMEOUT ${timeout}
        LABELS "ipc;${labels}"
    )
endfunction()

ipc_lab_add_test(test_common test_common.c)
ipc_lab_add_ipc_test(test_toolchain_spike test_toolchain_spike.c 90 "probe;cross-process")

ipc_lab_add_module(m01 sync_primitives.c)
ipc_lab_add_module(m02 fd_passing.c)
ipc_lab_add_module(m03 shared_memory.c)
ipc_lab_add_module(m04 pipes.c)
ipc_lab_add_module(m05 sysv_msg.c)
ipc_lab_add_module(m06 posix_mq.c)
ipc_lab_add_module(m07 semaphores.c)
ipc_lab_add_module(m08 signals.c)
ipc_lab_add_module(m09 unix_sockets.c)
ipc_lab_add_module(m10 inet_sockets.c)
ipc_lab_add_module(m11 epoll_events.c)
ipc_lab_add_module(m12 pidfd.c)
ipc_lab_add_module(m13 io_uring_ipc.c)
ipc_lab_add_module(m14 dbus_wire.c)
ipc_lab_add_module(m15 file_ipc.c)

ipc_lab_add_ipc_test(test_sync_primitives test_sync_primitives.c 60 "cross-process" ipc_lab_m01 ipc_lab_m03)
ipc_lab_add_ipc_test(test_fd_passing test_fd_passing.c 60 "cross-process;socket" ipc_lab_m02)
ipc_lab_add_ipc_test(test_shared_memory test_shared_memory.c 60 "cross-process;modern" ipc_lab_m03)
ipc_lab_add_ipc_test(test_pipes test_pipes.c 60 "cross-process" ipc_lab_m04)
ipc_lab_add_ipc_test(test_sysv_msg test_sysv_msg.c 60 "cross-process;legacy" ipc_lab_m05)
if(TARGET test_sysv_msg)
    set_tests_properties(test_sysv_msg PROPERTIES RUN_SERIAL TRUE)
endif()
ipc_lab_add_ipc_test(test_posix_mq test_posix_mq.c 60 "cross-process" ipc_lab_m06)
if(TARGET test_posix_mq)
    set_tests_properties(test_posix_mq PROPERTIES RUN_SERIAL TRUE)
endif()
ipc_lab_add_ipc_test(test_semaphores test_semaphores.c 60 "cross-process;legacy" ipc_lab_m07)
if(TARGET test_semaphores)
    set_tests_properties(test_semaphores PROPERTIES RUN_SERIAL TRUE)
endif()
ipc_lab_add_ipc_test(test_signals test_signals.c 60 "cross-process;signal" ipc_lab_m08)
ipc_lab_add_ipc_test(test_unix_sockets test_unix_sockets.c 60 "cross-process;socket" ipc_lab_m09 ipc_lab_m02)
ipc_lab_add_ipc_test(test_inet_sockets test_inet_sockets.c 60 "cross-process;socket" ipc_lab_m10 ipc_lab_m09)
ipc_lab_add_ipc_test(test_epoll_events test_epoll_events.c 60 "cross-process;event-loop" ipc_lab_m11 ipc_lab_m06 ipc_lab_m07 ipc_lab_m08)
ipc_lab_add_ipc_test(test_pidfd test_pidfd.c 60 "cross-process;modern;probe" ipc_lab_m12)
ipc_lab_add_ipc_test(test_io_uring test_io_uring.c 90 "cross-process;modern;probe" ipc_lab_m13)
ipc_lab_add_ipc_test(test_dbus_wire test_dbus_wire.c 60 "cross-process;socket" ipc_lab_m14)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_dbus_wire.c")
    add_executable(test_dbus_wire_binder tests/test_dbus_wire.c)
    target_link_libraries(test_dbus_wire_binder PRIVATE ipc_lab_common ipc_lab_m14)
    add_test(NAME test_dbus_wire_binder COMMAND test_dbus_wire_binder --case binder)
    set_tests_properties(test_dbus_wire_binder PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS "ipc;probe;legacy"
    )
endif()

ipc_lab_add_ipc_test(test_file_ipc test_file_ipc.c 60 "cross-process" ipc_lab_m15 ipc_lab_m01)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_probes.c")
    add_executable(test_probes tests/test_probes.c)
    target_link_libraries(test_probes PRIVATE ipc_lab_common)
    add_test(NAME test_probes COMMAND test_probes --case env)
    set_tests_properties(test_probes PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS "ipc;probe"
    )
    add_test(NAME test_probes_ipc_ns COMMAND test_probes --case ipc_ns)
    set_tests_properties(test_probes_ipc_ns PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS "ipc;probe"
    )
    add_test(NAME test_probes_io_uring_policy COMMAND test_probes --case io_uring_policy)
    set_tests_properties(test_probes_io_uring_policy PROPERTIES
        SKIP_RETURN_CODE 77 TIMEOUT 60 LABELS "ipc;probe;modern"
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/apps/ipc_demo.c")
    add_executable(ipc_demo apps/ipc_demo.c)
    target_link_libraries(ipc_demo PRIVATE
        ipc_lab_common ipc_lab_m01 ipc_lab_m02 ipc_lab_m03 ipc_lab_m04
        ipc_lab_m05 ipc_lab_m06 ipc_lab_m07 ipc_lab_m08 ipc_lab_m09
        ipc_lab_m10 ipc_lab_m11 ipc_lab_m12 ipc_lab_m13 ipc_lab_m14 ipc_lab_m15
    )
endif()

add_test(NAME check_pure_c COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check-pure-c.sh")
set_tests_properties(check_pure_c PROPERTIES TIMEOUT 60 LABELS "ipc;unit")

ipc_lab_report_config_probes()

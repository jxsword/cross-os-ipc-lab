# Enforce pure C17 + gcc toolchain (no CXX, no third-party libraries).
if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "ubuntu branch requires GCC as C compiler; got '${CMAKE_C_COMPILER_ID}'")
endif()

if(ENABLE_CXX OR CMAKE_CXX_COMPILER_LOADED)
    message(FATAL_ERROR "C++ is forbidden in this project")
endif()

add_compile_definitions(_GNU_SOURCE)

add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Wformat=2
    -Wshadow
)

if(CMAKE_C_COMPILER_VERSION VERSION_LESS 9)
    message(FATAL_ERROR "GCC >= 9 required for C17; got ${CMAKE_C_COMPILER_VERSION}")
endif()

message(STATUS "IPC Lab toolchain: GNU C ${CMAKE_C_COMPILER_VERSION}, std=c17, _GNU_SOURCE, -pthread")

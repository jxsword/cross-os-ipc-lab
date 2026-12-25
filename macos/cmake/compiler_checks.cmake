# Compiler / language policy helpers for the macOS IPC lab (pure C17, AppleClang only).

if(NOT CMAKE_C_COMPILER_ID STREQUAL "AppleClang")
  message(FATAL_ERROR
    "Only AppleClang is supported for the macOS IPC lab (got ${CMAKE_C_COMPILER_ID}).")
endif()

# Make sure no C++ language is ever enabled by this project or any included script.
if(CMAKE_CXX_COMPILER_LOADED)
  message(FATAL_ERROR "C++ must not be enabled. The project is pure C17.")
endif()

# 严格 -std=c17 下暴露 BSD/POSIX API（等价 ubuntu 分支的 _GNU_SOURCE 处理）。
add_compile_definitions(_DARWIN_C_SOURCE)

# Reassert the top-level C standard consistently for every target.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Optional sanitizer instrumentation (CI sanitizer job: -DIPC_LAB_SANITIZE=address,undefined).
if(IPC_LAB_SANITIZE)
  add_compile_options(-g -fno-omit-frame-pointer -fsanitize=address,undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

function(ipc_lab_apply_c_flags target)
  target_compile_options(${target} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:-Wall>
    $<$<COMPILE_LANGUAGE:C>:-Wextra>
    $<$<COMPILE_LANGUAGE:C>:-Wpedantic>
    $<$<COMPILE_LANGUAGE:C>:-Wformat=2>
    $<$<COMPILE_LANGUAGE:C>:-Wshadow>
  )
  # Verify that every listed source file is C (no C++ sources can sneak in).
  get_target_property(_srcs ${target} SOURCES)
  if(_srcs)
    foreach(_s IN LISTS _srcs)
      if(_s MATCHES "\\.(cpp|cxx|cc|c\\+\\+|hpp|hh|hxx|inl|ipp)$")
        message(FATAL_ERROR "Target ${target} lists forbidden C++ source: ${_s}")
      endif()
    endforeach()
  endif()
  # Also assert the C++ compiler is not active on this target.
  get_target_property(_langs ${target} LINKER_LANGUAGE)
  if(_langs AND NOT _langs STREQUAL "C")
    message(FATAL_ERROR "Target ${target} linker language must be C, got ${_langs}")
  endif()
endfunction()

# Compiler / language policy helpers for the Windows IPC lab (pure C17, MSVC only).

if(NOT MSVC)
  message(FATAL_ERROR "Only MSVC is supported for the Windows IPC lab.")
endif()

# Make sure no C++ language is ever enabled by this project or any included script.
if(CMAKE_CXX_COMPILER_LOADED)
  message(FATAL_ERROR "C++ must not be enabled. The project is pure C17.")
endif()

add_compile_definitions(
  UNICODE
  _UNICODE
  WIN32_LEAN_AND_MEAN
  NOMINMAX
  _CRT_SECURE_NO_WARNINGS
)

# Configure the top-level C standard consistently for every target.
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

function(ipc_lab_apply_c_flags target)
  target_compile_options(${target} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:/W4>
    $<$<COMPILE_LANGUAGE:C>:/utf-8>
    $<$<COMPILE_LANGUAGE:C>:/std:c17>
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

# Relax warnings for compiler-generated MIDL stubs only; handwritten code stays at /W4.
function(ipc_lab_relax_generated target)
  target_compile_options(${target} PRIVATE
    $<$<COMPILE_LANGUAGE:C>:/W0>
    $<$<COMPILE_LANGUAGE:C>:/wd4100>
    $<$<COMPILE_LANGUAGE:C>:/wd4201>
  )
endfunction()

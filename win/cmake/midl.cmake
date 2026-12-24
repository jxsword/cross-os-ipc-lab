# Helpers for locating and invoking the Windows SDK MIDL compiler.

set(_ipc_sdk_bin_hints
  "$ENV{WindowsSdkDir}bin/$ENV{WindowsSDKVersion}x64"
  "C:/Program Files (x86)/Windows Kits/10/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64"
)

find_program(IPC_LAB_MIDL_EXE
  NAMES midl midl.exe
  HINTS ${_ipc_sdk_bin_hints}
)

if(NOT IPC_LAB_MIDL_EXE)
  file(GLOB _ipc_midl_candidates
    "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/midl.exe"
  )
  if(_ipc_midl_candidates)
    list(SORT _ipc_midl_candidates)
    list(GET _ipc_midl_candidates -1 IPC_LAB_MIDL_EXE)
    set(IPC_LAB_MIDL_EXE "${IPC_LAB_MIDL_EXE}" CACHE FILEPATH "MIDL compiler" FORCE)
  endif()
endif()

if(NOT IPC_LAB_MIDL_EXE)
  message(FATAL_ERROR "midl.exe was not found; install the Windows SDK.")
endif()
message(STATUS "IPC lab MIDL compiler: ${IPC_LAB_MIDL_EXE}")

# Locate the Windows SDK IDL import folders (um/shared/winrt). COM IDL files
# import "unknwn.idl"/"oaidl.idl" (um) and "wtypes.idl" (shared); MIDL does not
# locate those on its own when invoked outside the SDK build environment.
set(IPC_LAB_SDK_IDL_INCLUDES "")
set(_ipc_sdk_inc_roots
  "C:/Program Files (x86)/Windows Kits/10/Include/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}"
)
if(DEFINED ENV{WindowsSdkDir} AND DEFINED ENV{WindowsSDKVersion})
  list(INSERT _ipc_sdk_inc_roots 0 "$ENV{WindowsSdkDir}Include/$ENV{WindowsSDKVersion}")
endif()
foreach(_root IN LISTS _ipc_sdk_inc_roots)
  if(EXISTS "${_root}/um/unknwn.idl" AND EXISTS "${_root}/shared/wtypes.idl")
    set(IPC_LAB_SDK_IDL_INCLUDES "${_root}/um" "${_root}/shared")
    if(EXISTS "${_root}/winrt")
      list(APPEND IPC_LAB_SDK_IDL_INCLUDES "${_root}/winrt")
    endif()
    break()
  endif()
endforeach()
if(NOT IPC_LAB_SDK_IDL_INCLUDES)
  file(GLOB _sdk_idl
    "C:/Program Files (x86)/Windows Kits/10/Include/*/um/unknwn.idl"
  )
  if(_sdk_idl)
    list(SORT _sdk_idl)
    list(GET _sdk_idl -1 _sdk_idl_last)
    get_filename_component(_um_dir "${_sdk_idl_last}" DIRECTORY)
    get_filename_component(_ver_root "${_um_dir}" DIRECTORY)
    set(IPC_LAB_SDK_IDL_INCLUDES "${_um_dir}" "${_ver_root}/shared")
    if(EXISTS "${_ver_root}/winrt")
      list(APPEND IPC_LAB_SDK_IDL_INCLUDES "${_ver_root}/winrt")
    endif()
  endif()
endif()
if(NOT IPC_LAB_SDK_IDL_INCLUDES)
  message(FATAL_ERROR "Windows SDK IDL include folders (um/shared) were not found.")
endif()

# ipc_lab_midl_run(<outdir> <idl> [APP_CONFIG] [SERVER_PREFIX <prefix>]
#                  [HEADER <file>] [CLIENT <file>] [SERVER <file>]
#                  [IID <file>] [PROXY <file>] [STUB <file>] [DLLDATA <file>]
#                  [TLB <file>] [OUTPUTS_VAR <var>] [EXTRA <args...>])
# Generates MIDL outputs in <outdir>; paths are appended to OUTPUTS_VAR.
function(ipc_lab_midl_run outdir idl)
  cmake_parse_arguments(ARG "APP_CONFIG" "SERVER_PREFIX" "HEADER;CLIENT;SERVER;IID;PROXY;STUB;DLLDATA;TLB;OUTPUTS_VAR" "EXTRA" ${ARGN})
  file(MAKE_DIRECTORY "${outdir}")
  set(_cmd "${IPC_LAB_MIDL_EXE}" /nologo /env x64 /out "${outdir}")
  if(ARG_APP_CONFIG)
    list(APPEND _cmd /app_config)
  endif()
  if(ARG_SERVER_PREFIX)
    list(APPEND _cmd /prefix server "${ARG_SERVER_PREFIX}")
  endif()
  foreach(_inc IN LISTS IPC_LAB_SDK_IDL_INCLUDES)
    list(APPEND _cmd /I "${_inc}")
  endforeach()
  set(_outs "")
  # MIDL switch names: /header, /cstub, /sstub, /iid, /proxy, /dlldata, /tlb.
  foreach(_kind IN ITEMS HEADER CLIENT SERVER IID PROXY STUB DLLDATA TLB)
    if(ARG_${_kind})
      if(_kind STREQUAL "HEADER")
        set(_sw "/header")
      elseif(_kind STREQUAL "CLIENT")
        set(_sw "/cstub")
      elseif(_kind STREQUAL "SERVER")
        set(_sw "/sstub")
      elseif(_kind STREQUAL "IID")
        set(_sw "/iid")
      elseif(_kind STREQUAL "PROXY")
        set(_sw "/proxy")
      elseif(_kind STREQUAL "STUB")
        set(_sw "/sstub")
      elseif(_kind STREQUAL "DLLDATA")
        set(_sw "/dlldata")
      elseif(_kind STREQUAL "TLB")
        set(_sw "/tlb")
      endif()
      list(APPEND _cmd "${_sw}" "${ARG_${_kind}}")
      list(APPEND _outs "${outdir}/${ARG_${_kind}}")
    endif()
  endforeach()
  if(ARG_EXTRA)
    list(APPEND _cmd ${ARG_EXTRA})
  endif()
  list(APPEND _cmd "${idl}")
  # MIDL invokes cl.exe as its preprocessor; make sure the MSVC toolchain
  # directory is on PATH even when the build runs outside a developer prompt.
  set(_midl_launcher "")
  get_filename_component(_cl_dir "${CMAKE_C_COMPILER}" DIRECTORY)
  if(_cl_dir AND EXISTS "${_cl_dir}/cl.exe")
    set(_midl_launcher "${CMAKE_COMMAND}" -E env "PATH=${_cl_dir}")
  endif()
  add_custom_command(
    OUTPUT ${_outs}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${outdir}"
    COMMAND ${_midl_launcher} ${_cmd}
    DEPENDS "${idl}"
    COMMENT "MIDL generating ${outdir} from ${idl}"
    VERBATIM
  )
  if(ARG_OUTPUTS_VAR)
    set(${ARG_OUTPUTS_VAR} ${_outs} PARENT_SCOPE)
  endif()
endfunction()

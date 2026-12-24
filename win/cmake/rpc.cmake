# MSRPC ncalrpc module: MIDL generated C stubs + handwritten client/server helpers.

set(IPC_RPC_IDL "${IPC_LAB_ROOT}/src/rpc/ipc_lab_rpc.idl")
set(IPC_RPC_GEN_DIR "${IPC_LAB_GENERATED_DIR}/rpc")

ipc_lab_midl_run("${IPC_RPC_GEN_DIR}" "${IPC_RPC_IDL}"
  APP_CONFIG
  SERVER_PREFIX srv_
  HEADER ipc_lab_rpc.h
  CLIENT ipc_lab_rpc_c.c
  SERVER ipc_lab_rpc_s.c
  OUTPUTS_VAR IPC_RPC_MIDL_OUTPUTS
)

add_library(ipc_rpc_stubs STATIC
  "${IPC_RPC_GEN_DIR}/ipc_lab_rpc_c.c"
  "${IPC_RPC_GEN_DIR}/ipc_lab_rpc_s.c"
)
target_include_directories(ipc_rpc_stubs PUBLIC "${IPC_RPC_GEN_DIR}")
target_link_libraries(ipc_rpc_stubs PUBLIC rpcrt4)
ipc_lab_relax_generated(ipc_rpc_stubs)

add_library(ipc_rpc STATIC
  src/rpc/rpc_client.c
  src/rpc/rpc_server.c
)
target_link_libraries(ipc_rpc PUBLIC ipc_common ipc_rpc_stubs rpcrt4)
ipc_lab_apply_c_flags(ipc_rpc)

ipc_lab_add_test(test_rpc_ncalrpc
  TIMEOUT 90
  LABELS "ipc;cross-process"
  SOURCES tests/test_rpc_ncalrpc.c
  LIBS ipc_rpc ws2_32
)

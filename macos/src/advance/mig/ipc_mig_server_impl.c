/*
 * M11: MIG server 侧用户实现（生成的桩分发到此）。
 * 头文件为 mig 构建期产物（build/mig/ipc_mig_server.h），由 CMake 提供 include 路径。
 */

#include "ipc_lab/common.h"

#include "ipc_mig_server.h"

#include <mach/mach.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

kern_return_t ipc_mig_srv_ping(mach_port_t server_port, int a, int b, int *sum)
{
    (void)server_port;
    if (sum == NULL) {
        return KERN_INVALID_ARGUMENT;
    }
    *sum = a + b;
    return KERN_SUCCESS;
}

kern_return_t ipc_mig_srv_twice(mach_port_t server_port, int v, int *r)
{
    (void)server_port;
    if (r == NULL) {
        return KERN_INVALID_ARGUMENT;
    }
    *r = v * 2;
    return KERN_SUCCESS;
}

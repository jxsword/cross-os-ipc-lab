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

/* 例程实现：对入参数组求和（dataCnt 为元素数）。 */
kern_return_t ipc_mig_srv_ping(mach_port_t server_port,
                               ipc_mig_data_t data,
                               mach_msg_type_number_t dataCnt,
                               int *sum)
{
    mach_msg_type_number_t i;
    int acc = 0;

    (void)server_port;
    if (sum == NULL) {
        return KERN_INVALID_ARGUMENT;
    }
    for (i = 0; i < dataCnt; i++) {
        acc += data[i];
    }
    *sum = acc;
    return KERN_SUCCESS;
}

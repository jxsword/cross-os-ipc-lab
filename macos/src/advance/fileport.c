/*
 * M12: fileport 封装（fd↔port 显式转换，调研档 §6）。
 * SPI 契约：fileport_makeport(fd, &port)、fileport_makefd(port)。
 * __has_include 守卫：SDK 无 <sys/fileport.h> 时编译 ENOSYS 存根（测试 skip）。
 */

#include "ipc_lab/fileport.h"

#include <errno.h>

#if __has_include(<sys/fileport.h>)
#include <sys/fileport.h>

int ipc_fileport_makeport(int fd, mach_port_t *out_port)
{
    fileport_t fp = MACH_PORT_NULL;

    if (out_port == NULL || fd < 0) {
        errno = EINVAL;
        return -1;
    }
    if (fileport_makeport(fd, &fp) != 0) {
        return -1; /* errno 已由 SPI 置位 */
    }
    *out_port = (mach_port_t)fp;
    return 0;
}

int ipc_fileport_makefd(mach_port_t port, int *out_fd)
{
    int fd;

    if (out_fd == NULL || !MACH_PORT_VALID(port)) {
        errno = EINVAL;
        return -1;
    }
    fd = fileport_makefd((fileport_t)port);
    if (fd < 0) {
        return -1;
    }
    *out_fd = fd;
    return 0;
}

#else /* 无 <sys/fileport.h>：ENOSYS 存根 */

int ipc_fileport_makeport(int fd, mach_port_t *out_port)
{
    (void)fd;
    (void)out_port;
    errno = ENOSYS;
    return -1;
}

int ipc_fileport_makefd(mach_port_t port, int *out_fd)
{
    (void)port;
    (void)out_fd;
    errno = ENOSYS;
    return -1;
}

#endif /* __has_include(<sys/fileport.h>) */

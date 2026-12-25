#ifndef IPC_LAB_COMMON_H
#define IPC_LAB_COMMON_H

/*
 * 通用工具头（S1 M10 公共库）。
 * 纯 C17；macOS 上以 _DARWIN_C_SOURCE 暴露 BSD/POSIX API。
 */

#include <errno.h>
#include <stdatomic.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define IPC_ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define IPC_UNUSED(x) ((void)(x))

/* Console/file output (UTF-8, mutex-serialized, line flushed). */
void ipc_out(const char *fmt, ...);
void ipc_outv(const char *fmt, va_list ap);

/* 唯一名：prefix_<pid>_<monotonic_ns>_<seq>（跨测试/跨进程防冲突）。 */
void ipc_make_unique_name(char *buf, size_t cap, const char *prefix);

/* 环境开关（1/true/yes 视为开）。 */
bool ipc_env_flag(const char *name);

/* 单调时钟毫秒值（harness 超时基准）。 */
uint64_t ipc_now_ms(void);

/* 全量写循环（处理 EINTR/部分写）。成功返回 0；失败返回 -1（errno 置位）。 */
int ipc_write_full(int fd, const void *buf, size_t len);

/* 恰好读满 len 字节；错误或意外 EOF 返回 -1（errno 置位）。 */
int ipc_read_full(int fd, void *buf, size_t len);

#endif /* IPC_LAB_COMMON_H */

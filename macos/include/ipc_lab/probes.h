#ifndef IPC_LAB_PROBES_H
#define IPC_LAB_PROBES_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/*
 * M10b 负向能力探针（S1 步骤3 随 Mach/kqueue 批次实现于 src/ipc/probes.c）：
 * 固化 docs/macOS-IPC机制调研.md 问题清单中的平台差异事实；
 * read-only、单进程断言，探针"结论性失败"不计为测试失败。
 */

typedef struct ipc_probe_result {
    const char *name;
    bool available;
    int err; /* 0 when available */
    char detail[192];
} ipc_probe_result;

/* 负向：__has_include(<mqueue.h>) == 0（macOS 从未实现 POSIX 消息队列）。 */
void ipc_probe_no_posix_mq(ipc_probe_result *out);

/* 负向：sem_init 在 macOS 返回 ENOSYS（仅 sem_open 可用，已标 deprecated）。 */
void ipc_probe_sem_init_enosys(ipc_probe_result *out);

/* 正向：LOCAL_PEERCRED / LOCAL_PEERPID 存在；SO_PEERCRED 宏不存在；
 * LOCAL_PEEREID/struct unpcbid 不存在（SDK 26 实证，调研档问题 #2 证据）。 */
void ipc_probe_local_peercred(ipc_probe_result *out);

/* 负向：SO_PEERCRED 宏在 macOS 不定义（Linux/FreeBSD 专属）。 */
void ipc_probe_no_so_peercred(ipc_probe_result *out);

/* 负向：AF_UNIX 抽象命名空间不可用（bind sun_path[0]=0 失败）。 */
void ipc_probe_no_abstract_unix(ipc_probe_result *out);

/* 问题 #13 实证：MACH_SEND_Q_FULL / MACH_SEND_WOULD_BLOCK 在 SDK 头中的定义情况（记入 CI 日志留档）。 */
void ipc_probe_mach_send_error_codes(ipc_probe_result *out);

#endif /* IPC_LAB_PROBES_H */

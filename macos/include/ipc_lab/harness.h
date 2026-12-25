#ifndef IPC_LAB_HARNESS_H
#define IPC_LAB_HARNESS_H

/*
 * 跨进程测试 harness（S1 M10）：
 *   - posix_spawn 拉起自身/指定可执行文件（子进程独立进程组）
 *   - 超时 SIGKILL 清理（先 TERM 后 KILL）
 *   - _NSGetExecutablePath 自路径解析
 *   - mkdtemp 临时目录 + 递归删除
 */

#include "ipc_lab/common.h"

#include <sys/types.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define IPC_LAB_PATH_MAX 1024

typedef struct ipc_child_process {
    pid_t pid; /* 子进程 pid（预期为独立进程组 leader） */
} ipc_child_process;

/* 解析当前可执行文件绝对路径（launchd plist ProgramArguments / spawn 必需）。 */
int ipc_self_path(char *buf, size_t cap);

/*
 * 拉起子进程。
 * exe == NULL 时拉起当前测试可执行文件自身；argv[0] 约定为程序路径。
 * 子进程被置入新进程组（pgid == pid），便于超时 killpg。
 * 成功返回 0；失败返回 -1（errno 已置）。
 */
int ipc_child_spawn(const char *exe, char *const argv[], ipc_child_process *out);

/*
 * 等待子进程退出，timeout_ms 内未退出则 terminate（TERM→KILL）并返回 -2。
 * 正常退出返回 0 并把退出码（信号死亡折算 128+sig）写入 *exit_code。
 */
int ipc_child_wait(ipc_child_process *child, unsigned timeout_ms, int *exit_code);

/* 终止子进程（SIGTERM 短宽限后 SIGKILL；优先 killpg，ESRCH 时回退 kill）。 */
void ipc_child_terminate(ipc_child_process *child);

/* 在 $TMPDIR 下用 mkdtemp 创建唯一临时目录（tag 参与命名）。 */
int ipc_create_temp_dir(char *path, size_t cap, const char *tag);

/* 递归删除目录树；路径不存在视为成功（幂等）。 */
int ipc_delete_tree(const char *path);

#endif /* IPC_LAB_HARNESS_H */

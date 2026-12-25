#ifndef IPC_LAB_POSIX_SHM_H
#define IPC_LAB_POSIX_SHM_H

/* M08: POSIX shm_open + mmap MAP_SHARED；named sem（deprecated，集中封装）（调研档 §6）。 */

#include "ipc_lab/common.h"

#include <semaphore.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/*
 * 创建唯一名 POSIX shm 对象（O_CREAT|O_EXCL，0600）并 ftruncate 到 size。
 * name_buf 回填实际对象名（'/' 前缀），供跨进程按名打开与 shm_unlink。
 */
int ipc_posix_shm_create_unique(char *name_buf, size_t name_cap, const char *tag,
                                size_t size, int *fd_out);

/* 按名打开已存在的 POSIX shm 对象（O_RDWR）。 */
int ipc_posix_shm_open(const char *name, int *fd_out);

int ipc_posix_shm_map(int fd, size_t size, void **addr);
int ipc_posix_shm_unmap(void *addr, size_t size);
int ipc_posix_shm_close(int fd);
int ipc_posix_shm_unlink(const char *name);

/* named sem（macOS 已标 deprecated；所有 sem_* 调用集中封装于 posix_shm.c，带 pragma 屏蔽告警）。 */
int ipc_posix_sem_create_unique(char *name_buf, size_t name_cap, const char *tag,
                                unsigned int value, sem_t **out);
int ipc_posix_sem_open_existing(const char *name, sem_t **out);
int ipc_posix_sem_wait(sem_t *s); /* 自动重试 EINTR */
int ipc_posix_sem_post(sem_t *s);
int ipc_posix_sem_close(sem_t *s);
int ipc_posix_sem_unlink(const char *name);

/* M10b 探针：sem_init 在 macOS 返回 ENOSYS（未命名信号量不支持）；rc 与 errno 经出参带回。 */
int ipc_posix_sem_init_probe(int *out_errno);

#endif /* IPC_LAB_POSIX_SHM_H */

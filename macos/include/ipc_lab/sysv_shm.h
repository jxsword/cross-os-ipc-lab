#ifndef IPC_LAB_SYSV_SHM_H
#define IPC_LAB_SYSV_SHM_H

/* M07: SysV 共享内存 + XSI 信号量（调研档 §6）。 */

#include "ipc_lab/common.h"

#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/shm.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* IPC_PRIVATE 创建共享段（0600）；成功返回 shmid。 */
int ipc_sysv_shm_create(size_t size);

/* 附着/分离。 */
int ipc_sysv_shm_attach(int shmid, void **addr);
int ipc_sysv_shm_detach(const void *addr);

/* 标记删除（IPC_RMID）。 */
int ipc_sysv_shm_destroy(int shmid);

/* XSI 信号量集（IPC_PRIVATE，0600）；成功返回 semid。 */
int ipc_sysv_sem_create(int nsems);

/* 设置第 idx 个信号量的值（SETVAL）。 */
int ipc_sysv_sem_set(int semid, int idx, int value);

/* P / V 操作（自动重试 EINTR）。 */
int ipc_sysv_sem_wait(int semid, int idx);
int ipc_sysv_sem_post(int semid, int idx);

/* 删除信号量集（IPC_RMID）。 */
int ipc_sysv_sem_destroy(int semid);

#endif /* IPC_LAB_SYSV_SHM_H */

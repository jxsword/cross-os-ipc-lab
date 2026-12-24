#ifndef IPC_LAB_SHARED_MEMORY_H
#define IPC_LAB_SHARED_MEMORY_H

#include <stddef.h>
#include <sys/types.h>

int ipc_shm_sysv_create(key_t key, size_t size, int *out_id);
void *ipc_shm_sysv_attach(int id, size_t size);
int ipc_shm_sysv_detach(void *addr);
int ipc_shm_sysv_remove(int id);

int ipc_shm_posix_create(const char *name, size_t size);
int ipc_shm_posix_open(const char *name);
int ipc_shm_posix_unlink(const char *name);

int ipc_shm_memfd_create(const char *name, int *out_fd);
int ipc_shm_memfd_seal(int fd, unsigned int seals);

#endif

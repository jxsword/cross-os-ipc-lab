#include "ipc_lab/shared_memory.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

int ipc_shm_sysv_create(key_t key, size_t size, int *out_id)
{
    int id = shmget(key, size, IPC_CREAT | IPC_EXCL | 0600);
    if (id < 0) {
        return -1;
    }
    *out_id = id;
    return 0;
}

void *ipc_shm_sysv_attach(int id, size_t size)
{
    (void)size;
    return shmat(id, NULL, 0);
}

int ipc_shm_sysv_detach(void *addr)
{
    return shmdt(addr);
}

int ipc_shm_sysv_remove(int id)
{
    return shmctl(id, IPC_RMID, NULL);
}

int ipc_shm_posix_create(const char *name, size_t size)
{
    int fd = shm_open(name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        return -1;
    }
    if (ftruncate(fd, (off_t)size) != 0) {
        int saved = errno;
        close(fd);
        (void)shm_unlink(name);
        errno = saved;
        return -1;
    }
    return fd;
}

int ipc_shm_posix_open(const char *name)
{
    return shm_open(name, O_RDWR, 0600);
}

int ipc_shm_posix_unlink(const char *name)
{
    return shm_unlink(name);
}

int ipc_shm_memfd_create(const char *name, int *out_fd)
{
    int fd = (int)syscall(SYS_memfd_create, name, MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd < 0) {
        return -1;
    }
    *out_fd = fd;
    return 0;
}

int ipc_shm_memfd_seal(int fd, unsigned int seals)
{
    return fcntl(fd, F_ADD_SEALS, (int)seals);
}

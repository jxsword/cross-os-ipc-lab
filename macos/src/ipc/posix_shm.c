#include "ipc_lab/posix_shm.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>

int ipc_posix_shm_create_unique(char *name_buf, size_t name_cap, const char *tag,
                                size_t size, int *fd_out)
{
    char unique[96];
    int fd;
    int n;

    if (name_buf == NULL || name_cap == 0 || fd_out == NULL) {
        errno = EINVAL;
        return -1;
    }
    ipc_make_unique_name(unique, sizeof(unique), (tag != NULL) ? tag : "ipclab-shm");
    n = snprintf(name_buf, name_cap, "/%s", unique);
    if (n < 0 || (size_t)n >= name_cap) {
        errno = ENAMETOOLONG;
        return -1;
    }
    fd = shm_open(name_buf, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) {
        return -1;
    }
    if (ftruncate(fd, (off_t)size) != 0) {
        int e = errno;
        close(fd);
        shm_unlink(name_buf);
        errno = e;
        return -1;
    }
    *fd_out = fd;
    return 0;
}

int ipc_posix_shm_open(const char *name, int *fd_out)
{
    int fd;

    if (name == NULL || name[0] == '\0' || fd_out == NULL) {
        errno = EINVAL;
        return -1;
    }
    fd = shm_open(name, O_RDWR, 0);
    if (fd < 0) {
        return -1;
    }
    *fd_out = fd;
    return 0;
}

int ipc_posix_shm_map(int fd, size_t size, void **addr)
{
    void *p = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);

    if (p == MAP_FAILED) {
        return -1;
    }
    *addr = p;
    return 0;
}

int ipc_posix_shm_unmap(void *addr, size_t size)
{
    return munmap(addr, size);
}

int ipc_posix_shm_close(int fd)
{
    return close(fd);
}

int ipc_posix_shm_unlink(const char *name)
{
    return shm_unlink(name);
}

/*
 * macOS 已将 POSIX named semaphore 标记 deprecated；按 PLAN 约定所有 sem_* 调用
 * 集中封装于此文件，告警仅在本段屏蔽（备选路径：M07 XSI 信号量）。
 */
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

int ipc_posix_sem_create_unique(char *name_buf, size_t name_cap, const char *tag,
                                unsigned int value, sem_t **out)
{
    char unique[96];
    sem_t *s;
    int n;

    if (name_buf == NULL || name_cap == 0 || out == NULL) {
        errno = EINVAL;
        return -1;
    }
    ipc_make_unique_name(unique, sizeof(unique), (tag != NULL) ? tag : "ipclab-sem");
    n = snprintf(name_buf, name_cap, "/%s", unique);
    if (n < 0 || (size_t)n >= name_cap) {
        errno = ENAMETOOLONG;
        return -1;
    }
    s = sem_open(name_buf, O_CREAT | O_EXCL, 0600, value);
    if (s == SEM_FAILED) {
        return -1;
    }
    *out = s;
    return 0;
}

int ipc_posix_sem_open_existing(const char *name, sem_t **out)
{
    sem_t *s;

    if (name == NULL || name[0] == '\0' || out == NULL) {
        errno = EINVAL;
        return -1;
    }
    s = sem_open(name, 0);
    if (s == SEM_FAILED) {
        return -1;
    }
    *out = s;
    return 0;
}

int ipc_posix_sem_wait(sem_t *s)
{
    for (;;) {
        if (sem_wait(s) == 0) {
            return 0;
        }
        if (errno == EINTR) {
            continue;
        }
        return -1;
    }
}

int ipc_posix_sem_post(sem_t *s)
{
    return sem_post(s);
}

int ipc_posix_sem_close(sem_t *s)
{
    return sem_close(s);
}

int ipc_posix_sem_unlink(const char *name)
{
    return sem_unlink(name);
}

int ipc_posix_sem_init_probe(int *out_errno)
{
    sem_t s;
    int rc;

    if (out_errno == NULL) {
        errno = EINVAL;
        return -1;
    }
    rc = sem_init(&s, 0, 1); /* macOS 预期 ENOSYS：未命名信号量不支持 */
    *out_errno = (rc != 0) ? errno : 0;
    return rc;
}

#pragma clang diagnostic pop

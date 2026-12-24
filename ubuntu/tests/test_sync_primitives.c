#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/sync_primitives.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <unistd.h>

static int child_futex(int fd)
{
    void *map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        return 10;
    }
    ipc_sync_area *a = (ipc_sync_area *)map;
    int expected = atomic_load(&a->futex_word);
    if (expected != 0) {
        return 11;
    }
    if (ipc_sync_futex_wait(&a->futex_word, expected, 4000) != 0) {
        return 12;
    }
    if (atomic_load(&a->futex_word) != 1) {
        return 13;
    }
    munmap(map, 4096);
    return 0;
}

static int child_mutex(int fd)
{
    void *map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        return 20;
    }
    ipc_sync_area *a = (ipc_sync_area *)map;
    for (int i = 0; i < 1000; ++i) {
        if (pthread_mutex_lock(&a->mutex) != 0) {
            return 21;
        }
        a->counter++;
        if (pthread_mutex_unlock(&a->mutex) != 0) {
            return 22;
        }
    }
    munmap(map, 4096);
    return 0;
}

static int child_ofd(const char *path, int dup_fd)
{
    /* dup_fd shares parent's open file description: OFD locks must NOT conflict. */
    if (ipc_sync_ofd_setlk(dup_fd, 0, 0, F_WRLCK) != 0) {
        return 30;
    }
    int own = open(path, O_RDWR | O_CLOEXEC);
    if (own < 0) {
        return 31;
    }
    /* Independent open file description: must conflict with parent's write lock. */
    if (ipc_sync_ofd_setlk(own, 0, 0, F_WRLCK) == 0) {
        close(own);
        return 32;
    }
    int e = errno;
    ipc_log("CHILD", "OFD 独立 open 锁冲突 errno=%s", ipc_format_errno(e));
    close(own);
    return (e == EAGAIN || e == EACCES) ? 0 : 33;
}

static int child_flock(const char *path)
{
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        return 40;
    }
    if (ipc_sync_flock_set(fd, LOCK_EX | LOCK_NB) == 0) {
        close(fd);
        return 41;
    }
    int e = errno;
    ipc_log("CHILD", "flock 冲突 errno=%s", ipc_format_errno(e));
    close(fd);
    return (e == EWOULDBLOCK || e == EAGAIN) ? 0 : 42;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "futex") == 0 && argc >= 4) {
            int fd;
            ipc_lab_parse_int(argv[3], &fd);
            return child_futex(fd);
        }
        if (strcmp(argv[2], "mutex") == 0 && argc >= 4) {
            int fd;
            ipc_lab_parse_int(argv[3], &fd);
            return child_mutex(fd);
        }
        if (strcmp(argv[2], "ofd") == 0 && argc >= 5) {
            int fd;
            ipc_lab_parse_int(argv[4], &fd);
            return child_ofd(argv[3], fd);
        }
        if (strcmp(argv[2], "flock") == 0 && argc >= 4) {
            return child_flock(argv[3]);
        }
        return 99;
    }

    ipc_test_begin("M01 sync primitives & file locks");
    int fd = -1;
    int lfd = -1;
    int dupfd = -1;
    void *map = NULL;
    char dir[64] = { 0 };
    char fullname[IPC_LAB_NAME_MAX + 4] = { 0 };
    char shmname[IPC_LAB_NAME_MAX];
    ipc_lab_unique_name(shmname, sizeof(shmname), "sync");
    snprintf(fullname, sizeof(fullname), "/%s", shmname);

    fd = ipc_shm_posix_create(fullname, 4096);
    if (fd < 0) {
        IPC_SKIP("shm_open 不可用: %s", ipc_last_error_string());
    }
    map = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    IPC_ASSERT(map != MAP_FAILED);
    ipc_sync_area *area = (ipc_sync_area *)map;
    if (ipc_sync_area_init(area) != 0) {
        goto cleanup;
    }

    /* 1. Cross-process futex wait/wake. */
    char fds[16];
    snprintf(fds, sizeof(fds), "%d", fd);
    const char *args_futex[] = { fds, NULL };
    pid_t pid = ipc_harness_spawn("futex", args_futex, fd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    ipc_lab_sleep_ms(40);
    atomic_store(&area->futex_word, 1);
    IPC_ASSERT(ipc_sync_futex_wake(&area->futex_word, 1) > 0);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "futex child status=%d", st);

    /* 2. Process-shared pthread mutex contention. */
    atomic_store(&area->futex_word, 0);
    area->counter = 0;
    const char *args_mutex[] = { fds, NULL };
    pid = ipc_harness_spawn("mutex", args_mutex, fd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    for (int i = 0; i < 1000; ++i) {
        IPC_ASSERT(pthread_mutex_lock(&area->mutex) == 0);
        area->counter++;
        IPC_ASSERT(pthread_mutex_unlock(&area->mutex) == 0);
    }
    st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "mutex child status=%d", st);
    IPC_ASSERT(area->counter == 2000);

    ipc_sync_area_destroy(area);
    munmap(map, 4096);
    map = NULL;
    close(fd);
    fd = -1;
    (void)ipc_shm_posix_unlink(fullname);

    /* 3. OFD locks: dup shares OFD, independent open conflicts. */
    if (ipc_lab_temp_dir(dir, sizeof(dir)) == NULL) {
        goto cleanup;
    }
    char path[128];
    snprintf(path, sizeof(path), "%s/lockfile", dir);
    lfd = open(path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    IPC_ASSERT(lfd >= 0);
    dupfd = dup(lfd);
    IPC_ASSERT(dupfd >= 0);
    IPC_ASSERT(ipc_sync_ofd_setlk(lfd, 0, 0, F_WRLCK) == 0);
    char fdstr[16];
    snprintf(fdstr, sizeof(fdstr), "%d", dupfd);
    const char *args_ofd[] = { path, fdstr, NULL };
    pid = ipc_harness_spawn("ofd", args_ofd, dupfd, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "ofd child status=%d", st);
    IPC_ASSERT(ipc_sync_ofd_setlk(lfd, 0, 0, F_UNLCK) == 0);
    int own = open(path, O_RDWR | O_CLOEXEC);
    IPC_ASSERT(own >= 0);
    IPC_ASSERT(ipc_sync_ofd_setlk(own, 0, 0, F_WRLCK) == 0);
    close(own);
    close(dupfd);
    close(lfd);
    lfd = -1;

    /* 4. flock conflicts independently of fcntl locks. */
    lfd = open(path, O_RDWR | O_CLOEXEC);
    IPC_ASSERT(ipc_sync_flock_set(lfd, LOCK_EX | LOCK_NB) == 0);
    const char *args_flock[] = { path, NULL };
    pid = ipc_harness_spawn("flock", args_flock, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "flock child status=%d", st);
    int posix_fd = open(path, O_RDWR | O_CLOEXEC);
    IPC_ASSERT(posix_fd >= 0);
    struct flock fl = { .l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 0 };
    IPC_ASSERT(fcntl(posix_fd, F_SETLK, &fl) == 0);
    close(posix_fd);
    IPC_ASSERT(ipc_sync_flock_set(lfd, LOCK_UN) == 0);
    close(lfd);

    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();

cleanup:
    if (map != NULL && map != MAP_FAILED) {
        ipc_sync_area_destroy(area);
        munmap(map, 4096);
    }
    if (fd >= 0) close(fd);
    if (lfd >= 0) close(lfd);
    if (dupfd >= 0) close(dupfd);
    (void)ipc_shm_posix_unlink(fullname);
    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();
}

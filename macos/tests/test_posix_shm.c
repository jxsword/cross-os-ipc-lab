/*
 * S1 步骤2 M08: POSIX shm + mmap + named sem 测试（§6）。
 *   - shm_open(O_CREAT|O_EXCL) + ftruncate + 双 MAP_SHARED 映射一致性 + unlink 后 ENOENT
 *   - 跨进程：shm 名与 sem 名经 argv 传子进程，named sem 同步 ping-pong
 *   - named sem 互斥时序：子进程持锁 100ms，父进程 wait 阻塞至 post
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/posix_shm.h"
#include "ipc_lab/test.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void test_shm_create_map_rw(void)
{
    char name[128];
    int fd = -1;
    unsigned char *a = NULL;
    unsigned char *b = NULL;
    struct stat st;
    int i;

    IPC_ASSERT(ipc_posix_shm_create_unique(name, sizeof(name), "ShmT", 4096, &fd) == 0);
    IPC_ASSERT(name[0] == '/');
    IPC_ASSERT(fd >= 0);
    if (fd < 0) {
        return;
    }
    IPC_ASSERT(ipc_posix_shm_map(fd, 4096, (void **)&a) == 0);
    IPC_ASSERT(ipc_posix_shm_map(fd, 4096, (void **)&b) == 0);
    if (a != NULL && b != NULL) {
        for (i = 0; i < 4096; i++) {
            a[i] = (unsigned char)(i ^ 0xA5);
        }
        IPC_ASSERT(memcmp(a, b, 4096) == 0);
    }
    IPC_ASSERT(fstat(fd, &st) == 0 && st.st_size == 4096);
    IPC_ASSERT(ipc_posix_shm_unmap(a, 4096) == 0);
    IPC_ASSERT(ipc_posix_shm_unmap(b, 4096) == 0);
    IPC_ASSERT(ipc_posix_shm_close(fd) == 0);
    fd = -1;
    IPC_ASSERT(ipc_posix_shm_unlink(name) == 0);
    IPC_ASSERT_MSG(ipc_posix_shm_open(name, &fd) < 0 && errno == ENOENT,
                   "expected ENOENT after unlink, errno=%s", ipc_format_last_errno());
    if (fd >= 0) {
        close(fd);
    }
}

static void test_shm_cross_process(void)
{
    char name[128];
    char semname[128];
    char self[IPC_LAB_PATH_MAX];
    char *argv[6];
    ipc_child_process child;
    int code = -1;
    int fd = -1;
    char *mem = NULL;
    sem_t *sx = NULL;

    IPC_ASSERT(ipc_posix_shm_create_unique(name, sizeof(name), "ShmX", 4096, &fd) == 0);
    if (fd < 0) {
        return;
    }
    IPC_ASSERT(ipc_posix_shm_map(fd, 4096, (void **)&mem) == 0);
    IPC_ASSERT(ipc_posix_sem_create_unique(semname, sizeof(semname), "ShmSem", 0, &sx) == 0);
    if (mem != NULL) {
        snprintf(mem, 128, "posix-hello-%llu", (unsigned long long)ipc_now_ms());
    }
    IPC_ASSERT(ipc_posix_sem_post(sx) == 0);

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "posix_worker";
    argv[3] = name;
    argv[4] = semname;
    argv[5] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    IPC_ASSERT(ipc_posix_sem_wait(sx) == 0);
    IPC_ASSERT(strncmp(mem, "posix-ack-", 10) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d errno=%s", code, ipc_format_last_errno());

    ipc_posix_sem_close(sx);
    ipc_posix_sem_unlink(semname);
    ipc_posix_shm_unmap(mem, 4096);
    ipc_posix_shm_close(fd);
    ipc_posix_shm_unlink(name);
}

static void test_sem_named_mutex(void)
{
    char semname[128];
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    sem_t *sx = NULL;

    IPC_ASSERT(ipc_posix_sem_create_unique(semname, sizeof(semname), "SemM", 1, &sx) == 0);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sem_taker";
    argv[3] = semname;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    /* 子进程持锁 100ms 后 post；父进程 wait 阻塞至子进程释放。 */
    IPC_ASSERT(ipc_posix_sem_wait(sx) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);
    IPC_ASSERT(ipc_posix_sem_post(sx) == 0);
    ipc_posix_sem_close(sx);
    ipc_posix_sem_unlink(semname);
}

static const ipc_test_case g_cases[] = {
    {"shm_create_map_rw", test_shm_create_map_rw},
    {"shm_cross_process", test_shm_cross_process},
    {"sem_named_mutex", test_sem_named_mutex},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "posix_worker") == 0 && argc >= 5) {
        int fd = -1;
        char *mem = NULL;
        sem_t *sx = NULL;
        int rc = 0;

        if (ipc_posix_shm_open(argv[3], &fd) != 0) {
            return 2;
        }
        if (ipc_posix_shm_map(fd, 4096, (void **)&mem) != 0) {
            close(fd);
            return 3;
        }
        if (ipc_posix_sem_open_existing(argv[4], &sx) != 0) {
            ipc_posix_shm_unmap(mem, 4096);
            close(fd);
            return 4;
        }
        if (ipc_posix_sem_wait(sx) != 0) {
            rc = 5;
        } else if (strncmp(mem, "posix-hello-", 12) != 0) {
            rc = 6;
        } else {
            snprintf(mem, 128, "posix-ack-%d", (int)getpid());
            if (ipc_posix_sem_post(sx) != 0) {
                rc = 7;
            }
        }
        ipc_posix_sem_close(sx);
        ipc_posix_shm_unmap(mem, 4096);
        close(fd);
        return rc;
    }
    if (strcmp(role, "sem_taker") == 0 && argc >= 4) {
        sem_t *sx = NULL;
        struct timespec ts = {0, 100 * 1000 * 1000}; /* 100ms */
        int rc = 0;

        if (ipc_posix_sem_open_existing(argv[3], &sx) != 0) {
            return 2;
        }
        if (ipc_posix_sem_wait(sx) != 0) {
            ipc_posix_sem_close(sx);
            return 3;
        }
        nanosleep(&ts, NULL);
        if (ipc_posix_sem_post(sx) != 0) {
            rc = 4;
        }
        ipc_posix_sem_close(sx);
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_posix_shm", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

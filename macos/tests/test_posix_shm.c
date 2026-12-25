/*
 * S1 步骤2 M08: POSIX shm + mmap + named sem 测试（§6）。
 *   - shm_open(O_CREAT|O_EXCL) + ftruncate + 双 MAP_SHARED 映射一致性 + unlink 后 ENOENT
 *   - 跨进程：shm 名与双 sem 名经 argv 传子进程，双信号量握手（go/done）避免父进程自消费竞态
 *   - named sem 阻塞时序：子进程持 100ms 后回执，父进程 wait 实测阻塞 ≥ 90ms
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
    /* macOS 可能对 shm 对象按页取整 st_size，断言 ≥ 申请值并回显实测。 */
    IPC_ASSERT_MSG(fstat(fd, &st) == 0 && st.st_size >= 4096,
                   "fstat size=%lld", (long long)st.st_size);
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
    char sem_go[128];
    char sem_done[128];
    char self[IPC_LAB_PATH_MAX];
    char *argv[7];
    ipc_child_process child;
    int code = -1;
    int fd = -1;
    char *mem = NULL;
    sem_t *sg = NULL;
    sem_t *sd = NULL;

    IPC_ASSERT(ipc_posix_shm_create_unique(name, sizeof(name), "ShmX", 4096, &fd) == 0);
    if (fd < 0) {
        return;
    }
    IPC_ASSERT(ipc_posix_shm_map(fd, 4096, (void **)&mem) == 0);
    /* 双信号量握手：sem_go 父→子放行，sem_done 子→父回执；避免父进程消费自己 post 的竞态。 */
    IPC_ASSERT(ipc_posix_sem_create_unique(sem_go, sizeof(sem_go), "ShmGo", 0, &sg) == 0);
    IPC_ASSERT(ipc_posix_sem_create_unique(sem_done, sizeof(sem_done), "ShmDone", 0, &sd) == 0);
    if (mem != NULL) {
        snprintf(mem, 128, "posix-hello-%llu", (unsigned long long)ipc_now_ms());
    }

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "posix_worker";
    argv[3] = name;
    argv[4] = sem_go;
    argv[5] = sem_done;
    argv[6] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    IPC_ASSERT(ipc_posix_sem_post(sg) == 0); /* 放行子进程 */
    IPC_ASSERT(ipc_posix_sem_wait(sd) == 0); /* 等子进程写入 ack 后回执 */
    IPC_ASSERT(strncmp(mem, "posix-ack-", 10) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d errno=%s", code, ipc_format_last_errno());

    ipc_posix_sem_close(sg);
    ipc_posix_sem_unlink(sem_go);
    ipc_posix_sem_close(sd);
    ipc_posix_sem_unlink(sem_done);
    ipc_posix_shm_unmap(mem, 4096);
    ipc_posix_shm_close(fd);
    ipc_posix_shm_unlink(name);
}

static void test_sem_named_mutex(void)
{
    char sem_go[128];
    char sem_done[128];
    char self[IPC_LAB_PATH_MAX];
    char *argv[6];
    ipc_child_process child;
    int code = -1;
    sem_t *sg = NULL;
    sem_t *sd = NULL;
    uint64_t t0;
    uint64_t t1;

    IPC_ASSERT(ipc_posix_sem_create_unique(sem_go, sizeof(sem_go), "SemGo", 0, &sg) == 0);
    IPC_ASSERT(ipc_posix_sem_create_unique(sem_done, sizeof(sem_done), "SemDone", 0, &sd) == 0);
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sem_taker";
    argv[3] = sem_go;
    argv[4] = sem_done;
    argv[5] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    /* 确定性时序：子进程阻塞在 sem_go.wait → 父进程 post 放行 → 子进程持 100ms 后 post
       sem_done → 父进程 wait 阻塞至回执，实测阻塞时长应 ≥ 90ms。 */
    IPC_ASSERT(ipc_posix_sem_post(sg) == 0);
    t0 = ipc_now_ms();
    IPC_ASSERT(ipc_posix_sem_wait(sd) == 0);
    t1 = ipc_now_ms();
    IPC_ASSERT_MSG(t1 - t0 >= 90, "blocking wait took %llu ms",
                   (unsigned long long)(t1 - t0));
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);
    ipc_posix_sem_close(sg);
    ipc_posix_sem_unlink(sem_go);
    ipc_posix_sem_close(sd);
    ipc_posix_sem_unlink(sem_done);
}

static const ipc_test_case g_cases[] = {
    {"shm_create_map_rw", test_shm_create_map_rw},
    {"shm_cross_process", test_shm_cross_process},
    {"sem_named_mutex", test_sem_named_mutex},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "posix_worker") == 0 && argc >= 6) {
        int fd = -1;
        char *mem = NULL;
        sem_t *sg = NULL;
        sem_t *sd = NULL;
        int rc = 0;

        if (ipc_posix_shm_open(argv[3], &fd) != 0) {
            return 2;
        }
        if (ipc_posix_shm_map(fd, 4096, (void **)&mem) != 0) {
            close(fd);
            return 3;
        }
        if (ipc_posix_sem_open_existing(argv[4], &sg) != 0) {
            ipc_posix_shm_unmap(mem, 4096);
            close(fd);
            return 4;
        }
        if (ipc_posix_sem_open_existing(argv[5], &sd) != 0) {
            ipc_posix_sem_close(sg);
            ipc_posix_shm_unmap(mem, 4096);
            close(fd);
            return 5;
        }
        if (ipc_posix_sem_wait(sg) != 0) {
            rc = 6;
        } else if (strncmp(mem, "posix-hello-", 12) != 0) {
            rc = 7;
        } else {
            snprintf(mem, 128, "posix-ack-%d", (int)getpid());
            if (ipc_posix_sem_post(sd) != 0) {
                rc = 8;
            }
        }
        ipc_posix_sem_close(sg);
        ipc_posix_sem_close(sd);
        ipc_posix_shm_unmap(mem, 4096);
        close(fd);
        return rc;
    }
    if (strcmp(role, "sem_taker") == 0 && argc >= 5) {
        sem_t *sg = NULL;
        sem_t *sd = NULL;
        struct timespec ts = {0, 100 * 1000 * 1000}; /* 100ms */
        int rc = 0;

        if (ipc_posix_sem_open_existing(argv[3], &sg) != 0) {
            return 2;
        }
        if (ipc_posix_sem_open_existing(argv[4], &sd) != 0) {
            ipc_posix_sem_close(sg);
            return 3;
        }
        if (ipc_posix_sem_wait(sg) != 0) {
            rc = 4;
        } else {
            nanosleep(&ts, NULL);
            if (ipc_posix_sem_post(sd) != 0) {
                rc = 5;
            }
        }
        ipc_posix_sem_close(sg);
        ipc_posix_sem_close(sd);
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

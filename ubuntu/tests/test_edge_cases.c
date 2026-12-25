#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <mqueue.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/msg.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/* ---------- S8-1 fd exhaustion (child-only, self-imposed rlimit) ----------
 * With soft=16 and fds 0..2 busy, an enforcing kernel yields 6 pipes then
 * EMFILE. Kernels that accept setrlimit but do not enforce it (observed on
 * WSL2: open/pipe2 keep succeeding past the soft limit) report 77 so the
 * entry becomes an honest CTest SKIP. */

static int child_nofile(void)
{
    struct rlimit rl;
    if (getrlimit(RLIMIT_NOFILE, &rl) != 0) {
        ipc_log("CHILD", "getrlimit 失败 errno=%s", ipc_last_error_string());
        return 10;
    }
    struct rlimit nl = { 16, rl.rlim_max };
    if (setrlimit(RLIMIT_NOFILE, &nl) != 0) {
        ipc_log("CHILD", "setrlimit 失败 errno=%s", ipc_last_error_string());
        return 11;
    }
    int opened = 0;
    for (int i = 0; i < 64; ++i) {
        int p[2];
        if (pipe2(p, O_CLOEXEC) == 0) {
            close(p[0]);
            close(p[1]);
            opened++;
            continue;
        }
        if (errno == EMFILE) {
            return opened >= 4 ? 0 : 12;
        }
        ipc_log("CHILD", "pipe2 errno=%s (期望 EMFILE)", ipc_last_error_string());
        return 13;
    }
    /* Soft limit 16 with 3 busy fds allows at most 6 pipes; more means the
     * kernel accepted setrlimit without enforcing it. */
    return opened > 6 ? 77 : 14;
}

/* ---------- S8-1 POSIX MQ queue quota (RUN_SERIAL) ---------- */

static int cleanup_leftover_mqueues(void)
{
    /* /dev/mqueue lists POSIX MQ objects as files; remove our leftovers from
     * previously crashed runs so the quota fill starts from a known point. */
    DIR *d = opendir("/dev/mqueue");
    if (d == NULL) {
        return -1;
    }
    int removed = 0;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strncmp(ent->d_name, "ipc_lab_", 8) == 0) {
            if (mq_unlink(ent->d_name) == 0) {
                removed++;
            }
        }
    }
    closedir(d);
    return removed;
}

static void case_mq_quota(void)
{
    ipc_test_begin("S8-1 POSIX MQ queues_max 配额边界");
    int removed = cleanup_leftover_mqueues();
    if (removed > 0) {
        ipc_test_note("预清理 %d 个历史 ipc_lab_* mqueue 残留", removed);
    }
    mqd_t *ids = calloc(1024, sizeof(mqd_t));
    char (*names)[64] = calloc(1024, sizeof(*names));
    if (ids == NULL || names == NULL) {
        free(ids);
        free(names);
        IPC_SKIP("calloc 失败");
    }
    int opened = 0;
    int failed_errno = 0;
    for (int i = 0; i < 1024; ++i) {
        snprintf(names[i], 64, "/ipc_lab_quota_%d_%d", (int)getpid(), i);
        mqd_t mq = mq_open(names[i], O_CREAT | O_EXCL | O_RDWR, 0600, NULL);
        if (mq == (mqd_t)-1) {
            failed_errno = errno;
            break;
        }
        ids[opened++] = mq;
    }
    IPC_ASSERT(opened > 0);
    if (failed_errno != 0) {
        IPC_ASSERT_MSG(failed_errno == ENOSPC || failed_errno == EMFILE,
                       "配额失败 errno=%s (opened=%d)", ipc_format_errno(failed_errno),
                       opened);
        ipc_test_note("queues_max 边界：成功 %d 个后 errno=%s", opened,
                      ipc_format_errno(failed_errno));
    } else {
        ipc_test_note("打开 %d 个未触上限（cap=1024），不伪造失败", opened);
    }
    for (int i = 0; i < opened; ++i) {
        mq_close(ids[i]);
        (void)mq_unlink(names[i]);
    }
    free(ids);
    free(names);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

/* ---------- S8-1 SysV bounded quota probe ---------- */

static int read_int_from(const char *path, long *out)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return -1;
    }
    long v[4] = { 0, 0, 0, 0 };
    int n = fscanf(f, "%ld %ld %ld %ld", &v[0], &v[1], &v[2], &v[3]);
    fclose(f);
    if (n < 1) {
        return -1;
    }
    *out = v[n - 1];
    if (strcmp(path, "/proc/sys/kernel/sem") == 0) {
        *out = v[3]; /* semmni is the 4th field */
    }
    return 0;
}

static void case_sysv_quota(void)
{
    ipc_test_begin("S8-1 SysV msgmni/semmni 有界填充探针");

    long msgmni = 0;
    int have = read_int_from("/proc/sys/kernel/msgmni", &msgmni) == 0;
    if (!have) {
        ipc_test_note("msgmni 读取失败 errno=%s", ipc_last_error_string());
        msgmni = 4096;
    }
    long cap = msgmni < 4096 ? msgmni : 4096;
    int *ids = calloc((size_t)cap, sizeof(int));
    if (ids == NULL) {
        IPC_SKIP("calloc 失败");
    }
    int opened = 0;
    int failed_errno = 0;
    for (long i = 0; i < cap; ++i) {
        int id = msgget(IPC_PRIVATE, IPC_CREAT | IPC_EXCL | 0600);
        if (id < 0) {
            failed_errno = errno;
            break;
        }
        ids[opened++] = id;
    }
    IPC_ASSERT(opened > 0);
    if (failed_errno != 0) {
        IPC_ASSERT_MSG(failed_errno == ENOSPC || failed_errno == ENOMEM,
                       "msgmni 填充失败 errno=%s (opened=%d)",
                       ipc_format_errno(failed_errno), opened);
        ipc_test_note("msgmni=%ld，成功 %ld 个后 errno=%s", msgmni, opened,
                      ipc_format_errno(failed_errno));
    } else {
        ipc_test_note("msgmni=%ld，有界填充 %ld 个未失败（cap=4096）", msgmni, cap);
    }
    for (int i = 0; i < opened; ++i) {
        (void)msgctl(ids[i], IPC_RMID, NULL);
    }
    free(ids);
    ids = NULL;

    long semmni = 0;
    have = read_int_from("/proc/sys/kernel/sem", &semmni) == 0;
    if (!have) {
        ipc_test_note("semmni 读取失败 errno=%s", ipc_last_error_string());
        semmni = 4096;
    }
    cap = semmni < 4096 ? semmni : 4096;
    ids = calloc((size_t)cap, sizeof(int));
    if (ids == NULL) {
        IPC_SKIP("calloc 失败");
    }
    opened = 0;
    failed_errno = 0;
    for (long i = 0; i < cap; ++i) {
        int id = semget(IPC_PRIVATE, 1, IPC_CREAT | IPC_EXCL | 0600);
        if (id < 0) {
            failed_errno = errno;
            break;
        }
        ids[opened++] = id;
    }
    IPC_ASSERT(opened > 0);
    if (failed_errno != 0) {
        IPC_ASSERT_MSG(failed_errno == ENOSPC || failed_errno == ENOMEM,
                       "semmni 填充失败 errno=%s (opened=%d)",
                       ipc_format_errno(failed_errno), opened);
        ipc_test_note("semmni=%ld，成功 %ld 个后 errno=%s", semmni, opened,
                      ipc_format_errno(failed_errno));
    } else {
        ipc_test_note("semmni=%ld，有界填充 %ld 个未失败（cap=4096）", semmni, cap);
    }
    for (int i = 0; i < opened; ++i) {
        (void)semctl(ids[i], 0, IPC_RMID);
    }
    free(ids);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

/* ---------- S8-1 name boundaries ---------- */

static void test_name_boundaries(void)
{
    ipc_test_begin("S8-1 名称边界 sun_path/抽象名/mq/shm");

    /* Direct kernel-path construction: our wrapper pre-validates lengths, so
     * exercise bind(2) semantics itself here. addrlen 111 > sizeof 110 forces
     * EINVAL before the path is inspected. */
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    IPC_ASSERT(s >= 0);
    struct sockaddr_un a;
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    memset(a.sun_path, 'a', 100); /* pathname overlong, not NUL-terminated */
    socklen_t alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 109);
    int rc = bind(s, (struct sockaddr *)&a, alen);
    IPC_ASSERT_MSG(rc != 0 && (errno == EINVAL || errno == ENAMETOOLONG),
                   "sun_path 超长 bind errno=%s", ipc_last_error_string());
    close(s);

    s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    IPC_ASSERT(s >= 0);
    memset(&a, 0, sizeof(a));
    a.sun_family = AF_UNIX;
    a.sun_path[0] = '\0';
    memset(a.sun_path + 1, 'b', 100); /* abstract name 108 bytes -> addrlen 111 */
    alen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + 108);
    rc = bind(s, (struct sockaddr *)&a, alen);
    IPC_ASSERT_MSG(rc != 0 && (errno == EINVAL || errno == ENAMETOOLONG),
                   "抽象名超长 bind errno=%s", ipc_last_error_string());
    close(s);

    char longname[312];
    memset(longname, 'x', 300);
    longname[300] = '\0';
    char mqname[400];
    snprintf(mqname, sizeof(mqname), "/ipc_lab_%s", longname);
    IPC_ASSERT_ERRNO(mq_open(mqname, O_CREAT | O_RDWR, 0600, NULL), ENAMETOOLONG);
    char shmname[400];
    snprintf(shmname, sizeof(shmname), "/ipc_lab_%s", longname);
    IPC_ASSERT_ERRNO(shm_open(shmname, O_CREAT | O_RDWR, 0600), ENAMETOOLONG);
    (void)ipc_test_end();
}

/* ---------- S8-1 short / partial reads ---------- */

static void fill_pattern(unsigned char *p, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        p[i] = (unsigned char)(i % 251);
    }
}

static int check_pattern(const unsigned char *p, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        if (p[i] != (unsigned char)(i % 251)) {
            return -1;
        }
    }
    return 0;
}

static void test_partial_reads(void)
{
    ipc_test_begin("S8-1 STREAM/pipe 短读与补齐");
    unsigned char out[100], buf[100];
    fill_pattern(out, sizeof(out));

    int sv[2] = { -1, -1 };
    IPC_ASSERT(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0);
    IPC_ASSERT(send(sv[0], out, sizeof(out), MSG_NOSIGNAL) == (ssize_t)sizeof(out));
    ssize_t n = recv(sv[1], buf, 40, 0);
    IPC_ASSERT(n == 40);
    IPC_ASSERT(ipc_lab_read_exact(sv[1], buf + 40, 60) == 60);
    IPC_ASSERT(check_pattern(buf, sizeof(buf)) == 0);
    close(sv[0]);
    close(sv[1]);

    int p[2] = { -1, -1 };
    IPC_ASSERT(pipe2(p, O_CLOEXEC) == 0);
    IPC_ASSERT(ipc_lab_write_exact(p[1], out, sizeof(out)) == (ssize_t)sizeof(out));
    n = read(p[0], buf, 40);
    IPC_ASSERT(n == 40);
    IPC_ASSERT(ipc_lab_read_exact(p[0], buf + 40, 60) == 60);
    IPC_ASSERT(check_pattern(buf, sizeof(buf)) == 0);
    close(p[0]);
    close(p[1]);
    (void)ipc_test_end();
}

/* ---------- S8-1 fd exhaustion entry (own CTest case) ---------- */

static void case_nofile(void)
{
    ipc_test_begin("S8-1 fd 耗尽 EMFILE（自身 rlimit）");
    const char *args[] = { NULL };
    pid_t pid = ipc_harness_spawn("nofile", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    if (st == 77) {
        IPC_SKIP("内核接受 setrlimit 但未强制 RLIMIT_NOFILE（pipe 超过 soft=16 仍成功），"
                 "fd 耗尽路径按环境限制跳过");
    }
    IPC_ASSERT_MSG(st == 0, "nofile child status=%d", st);
    (void)ipc_test_end();
    return;
cleanup:
    (void)ipc_test_end();
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "nofile") == 0) {
        return child_nofile();
    }
    const char *which = (argc >= 3 && strcmp(argv[1], "--case") == 0) ? argv[2] : "default";
    if (strcmp(which, "nofile") == 0) {
        case_nofile();
        return ipc_test_cumulative_failed > 0 ? 1 : 0;
    }
    if (strcmp(which, "mq_quota") == 0) {
        case_mq_quota();
        return ipc_test_cumulative_failed > 0 ? 1 : 0;
    }
    if (strcmp(which, "sysv_quota") == 0) {
        case_sysv_quota();
        return ipc_test_cumulative_failed > 0 ? 1 : 0;
    }
    test_name_boundaries();
    test_partial_reads();
    return ipc_test_cumulative_failed > 0 ? 1 : 0;
}

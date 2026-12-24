#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/file_ipc.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/sync_primitives.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/syscall.h>
#include <unistd.h>

#define EVENT_BUF 4096

static int child_publisher(const char *dir)
{
    const char *payload = "L0-shared-byte-carrier";
    int used = 0;
    ipc_log("CHILD", "publish start t=%d dir=%s", ipc_lab_now_ms(), dir);
    if (ipc_file_publish(dir, "published.txt", payload, strlen(payload), &used) != 0) {
        ipc_log("CHILD", "publish failed errno=%s", ipc_last_error_string());
        return 10;
    }
    ipc_log("CHILD", "publish done t=%d used_renameat2=%d", ipc_lab_now_ms(), used);
    return 0;
}

static int child_flock_contender(const char *path)
{
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return 20;
    if (flock(fd, LOCK_EX | LOCK_NB) == 0) {
        close(fd);
        return 21;
    }
    int e = errno;
    ipc_log("CHILD", "flock 文件锁冲突 errno=%s", ipc_format_errno(e));
    close(fd);
    return (e == EWOULDBLOCK || e == EAGAIN) ? 0 : 22;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "publish") == 0) return child_publisher(argv[3]);
        if (strcmp(argv[2], "lock") == 0) return child_flock_contender(argv[3]);
        return 99;
    }

    ipc_test_begin("M15 L0 文件原子交换 + inotify + 文件锁辅助");
    char dir[64] = { 0 };
    char path[160] = { 0 };
    int ino = -1;
    int lockfd = -1;

    if (ipc_lab_temp_dir(dir, sizeof(dir)) == NULL) {
        IPC_SKIP("mkdtemp 失败: %s", ipc_last_error_string());
    }
    ino = ipc_inotify_init_fd();
    IPC_ASSERT(ino >= 0);
    IPC_ASSERT(ipc_inotify_watch(ino, dir,
                                 IN_MOVED_TO | IN_MOVED_FROM | IN_CLOSE_WRITE |
                                 IN_CREATE | IN_DELETE) >= 0);

    const char *args[] = { dir, NULL };
    pid_t pid = ipc_harness_spawn("publish", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);

    unsigned char raw[EVENT_BUF];
    struct inotify_event *ev = (struct inotify_event *)raw;
    int got_moved_to = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 3000;
    while (!got_moved_to && ipc_lab_now_ms() < deadline) {
        ssize_t got = ipc_inotify_next_event(ino, raw, sizeof(raw), 200);
        if (got <= 0) {
            continue;
        }
        for (size_t off = 0; off + sizeof(struct inotify_event) <= (size_t)got; ) {
            ev = (struct inotify_event *)(raw + off);
            if ((ev->mask & IN_MOVED_TO) &&
                ev->len > 0 && strcmp(ev->name, "published.txt") == 0) {
                got_moved_to = 1;
            }
            off += sizeof(struct inotify_event) + ev->len;
        }
    }
    IPC_ASSERT(got_moved_to == 1);
    snprintf(path, sizeof(path), "%s/published.txt", dir);
    char content[128] = { 0 };
    int rfd = open(path, O_RDONLY | O_CLOEXEC);
    IPC_ASSERT(rfd >= 0);
    IPC_ASSERT(ipc_lab_read_exact(rfd, content, sizeof(content) - 1) > 0);
    IPC_ASSERT(strcmp(content, "L0-shared-byte-carrier") == 0);
    close(rfd);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    /* OFD + flock coordination on published file. */
    lockfd = open(path, O_RDWR | O_CLOEXEC);
    IPC_ASSERT(lockfd >= 0);
    IPC_ASSERT(ipc_sync_ofd_setlk(lockfd, 0, 0, F_WRLCK) == 0);
    IPC_ASSERT(ipc_sync_flock_set(lockfd, LOCK_EX | LOCK_NB) == 0);
    const char *args_lock[] = { path, NULL };
    pid = ipc_harness_spawn("lock", args_lock, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    IPC_ASSERT(ipc_sync_flock_set(lockfd, LOCK_UN) == 0);
    IPC_ASSERT(ipc_sync_ofd_setlk(lockfd, 0, 0, F_UNLCK) == 0);
    close(lockfd);
    lockfd = -1;

    /* renameat2(RENAME_NOREPLACE) optional capability probe. */
    char src_probe[160], dst_probe[160];
    snprintf(src_probe, sizeof(src_probe), "%s/rn-src", dir);
    snprintf(dst_probe, sizeof(dst_probe), "%s/rn-dst", dir);
    int wfd = open(src_probe, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    IPC_ASSERT(wfd >= 0);
    close(wfd);
    long r2 = syscall(SYS_renameat2, AT_FDCWD, src_probe, AT_FDCWD, dst_probe, 1u);
    ipc_test_note("renameat2(RENAME_NOREPLACE) probe rc=%ld errno=%s",
                  r2, ipc_last_error_string());
    if (r2 == 0) {
        unlink(dst_probe);
    } else {
        unlink(src_probe);
    }

    /* O_TMPFILE optional capability probe. */
    int tfd = ipc_file_oTMPFILE_probe(dir);
    if (tfd < 0) {
        ipc_test_note("O_TMPFILE 探针 errno=%s (P1/可选子项跳过)",
                      ipc_last_error_string());
    } else {
        ipc_test_note("O_TMPFILE 可用 fd=%d", tfd);
        close(tfd);
    }

    close(ino);
    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();

cleanup:
    if (ino >= 0) close(ino);
    if (lockfd >= 0) close(lockfd);
    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();
}

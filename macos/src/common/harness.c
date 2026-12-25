#include "ipc_lab/harness.h"
#include "ipc_lab/error.h"

#include <crt_externs.h>
#include <ftw.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>

static char **ipc_environ(void)
{
    return *_NSGetEnviron();
}

static void ipc_sleep_ms(long ms)
{
    struct timespec ts;

    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

int ipc_self_path(char *buf, size_t cap)
{
    char raw[IPC_LAB_PATH_MAX];
    uint32_t size = (uint32_t)sizeof(raw);
    char *resolved;
    size_t n;

    if (buf == NULL || cap == 0) {
        return -1;
    }
    if (_NSGetExecutablePath(raw, &size) != 0) {
        return -1; /* 缓冲不足（IPC_LAB_PATH_MAX 足够容纳常规路径） */
    }
    resolved = realpath(raw, NULL);
    if (resolved != NULL) {
        n = strlen(resolved);
        if (n + 1 > cap) {
            free(resolved);
            return -1;
        }
        memcpy(buf, resolved, n + 1);
        free(resolved);
    } else {
        n = strlen(raw);
        if (n + 1 > cap) {
            return -1;
        }
        memcpy(buf, raw, n + 1);
    }
    return 0;
}

int ipc_child_spawn(const char *exe, char *const argv[], ipc_child_process *out)
{
    const char *prog = exe;
    char self[IPC_LAB_PATH_MAX];
    posix_spawnattr_t attr;
    pid_t pid = -1;
    int rc;

    if (out == NULL || argv == NULL || argv[0] == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (prog == NULL) {
        if (ipc_self_path(self, sizeof(self)) != 0) {
            return -1;
        }
        prog = self;
    }
    rc = posix_spawnattr_init(&attr);
    if (rc != 0) {
        errno = rc;
        return -1;
    }
    /* 子进程独立进程组（pgid = 子 pid），超时可 killpg 清理。 */
    (void)posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
    (void)posix_spawnattr_setpgroup(&attr, 0);
    rc = posix_spawn(&pid, prog, NULL, &attr, argv, ipc_environ());
    posix_spawnattr_destroy(&attr);
    if (rc != 0) {
        errno = rc;
        return -1;
    }
    out->pid = pid;
    return 0;
}

int ipc_child_wait(ipc_child_process *child, unsigned timeout_ms, int *exit_code)
{
    uint64_t deadline;

    if (child == NULL || child->pid <= 0) {
        errno = EINVAL;
        return -1;
    }
    deadline = ipc_now_ms() + timeout_ms;
    for (;;) {
        int status = 0;
        pid_t r = waitpid(child->pid, &status, WNOHANG);

        if (r == child->pid) {
            if (WIFEXITED(status)) {
                if (exit_code != NULL) {
                    *exit_code = WEXITSTATUS(status);
                }
                return 0;
            }
            if (WIFSIGNALED(status)) {
                if (exit_code != NULL) {
                    *exit_code = 128 + WTERMSIG(status);
                }
                return 0;
            }
            continue;
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (ipc_now_ms() >= deadline) {
            ipc_child_terminate(child);
            (void)waitpid(child->pid, &status, 0);
            return -2;
        }
        ipc_sleep_ms(20);
    }
}

void ipc_child_terminate(ipc_child_process *child)
{
    if (child == NULL || child->pid <= 0) {
        return;
    }
    (void)kill(child->pid, SIGTERM);
    ipc_sleep_ms(200);
    if (killpg(child->pid, SIGKILL) != 0 && errno == ESRCH) {
        (void)kill(child->pid, SIGKILL);
    }
    ipc_sleep_ms(50);
}

static int ipc_rm_cb(const char *fpath, const struct stat *sb, int typeflag, struct FTW *ftwbuf)
{
    IPC_UNUSED(sb);
    IPC_UNUSED(ftwbuf);
    if (typeflag == FTW_DP || typeflag == FTW_D) {
        return rmdir(fpath);
    }
    return unlink(fpath);
}

int ipc_delete_tree(const char *path)
{
    struct stat st;

    if (path == NULL || path[0] == '\0') {
        errno = EINVAL;
        return -1;
    }
    if (lstat(path, &st) != 0) {
        return (errno == ENOENT) ? 0 : -1;
    }
    if (S_ISDIR(st.st_mode)) {
        return nftw(path, ipc_rm_cb, 64, FTW_DEPTH | FTW_PHYS);
    }
    return unlink(path);
}

int ipc_create_temp_dir(char *path, size_t cap, const char *tag)
{
    const char *base;
    char unique[128];
    char tmpl[IPC_LAB_PATH_MAX];
    int n;

    if (path == NULL || cap == 0) {
        errno = EINVAL;
        return -1;
    }
    base = getenv("TMPDIR");
    if (base == NULL || base[0] == '\0') {
        base = "/tmp";
    }
    ipc_make_unique_name(unique, sizeof(unique), (tag != NULL) ? tag : "ipclab");
    n = snprintf(tmpl, sizeof(tmpl), "%s/%s.XXXXXX", base, unique);
    if (n < 0 || (size_t)n >= sizeof(tmpl) || (size_t)n >= cap) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (mkdtemp(tmpl) == NULL) {
        return -1;
    }
    memcpy(path, tmpl, (size_t)n + 1);
    return 0;
}

#include "ipc_lab/file_ipc.h"
#include "ipc_lab/common.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE 1
#endif

int ipc_file_publish(const char *dir, const char *name,
                     const void *data, size_t len, int *out_used_renameat2)
{
    if (dir == NULL || name == NULL) {
        errno = EINVAL;
        return -1;
    }
    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    if (dlen + nlen + 32 > 512) {
        errno = ENAMETOOLONG;
        return -1;
    }
    char tmpl[512], target[512];
    snprintf(tmpl, sizeof(tmpl), "%s/.tmp-XXXXXX", dir);
    snprintf(target, sizeof(target), "%s/%s", dir, name);

    int fd = mkstemp(tmpl);
    if (fd < 0) {
        return -1;
    }
    if (ipc_lab_write_exact(fd, data, len) != (ssize_t)len) {
        int saved = errno;
        close(fd);
        unlink(tmpl);
        errno = saved;
        return -1;
    }
    close(fd);

    /* POSIX rename() is atomic within the same directory and emits IN_MOVED_TO. */
    if (rename(tmpl, target) == 0) {
        if (out_used_renameat2 != NULL) *out_used_renameat2 = 0;
        return 0;
    }
    int saved = errno;
    unlink(tmpl);
    errno = saved;
    return -1;
}

int ipc_inotify_init_fd(void)
{
    return inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
}

int ipc_inotify_watch(int fd, const char *path, uint32_t mask)
{
    return inotify_add_watch(fd, path, mask);
}

ssize_t ipc_inotify_next_event(int fd, void *raw_buf, size_t cap, int timeout_ms)
{
    if (raw_buf == NULL || cap < sizeof(struct inotify_event) + 256) {
        errno = EINVAL;
        return -1;
    }
    int r = ipc_lab_wait_readable(fd, timeout_ms);
    if (r != 1) {
        errno = r == 0 ? ETIMEDOUT : errno;
        return -1;
    }
    return read(fd, raw_buf, cap);
}

int ipc_file_oTMPFILE_probe(const char *dir)
{
#ifdef O_TMPFILE
    return open(dir, O_TMPFILE | O_RDWR | O_CLOEXEC, 0600);
#else
    (void)dir;
    errno = EOPNOTSUPP;
    return -1;
#endif
}

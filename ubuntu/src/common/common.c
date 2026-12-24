#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <dirent.h>
#include <errno.h>
#include <stdatomic.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static _Atomic unsigned int g_name_counter = 0;

void ipc_lab_unique_name(char *buf, size_t cap, const char *module)
{
    unsigned int seq = atomic_fetch_add(&g_name_counter, 1u) + 1u;
    int n = snprintf(buf, cap, "ipc_lab_%s_%ld_%u", module,
                     (long)getpid(), seq);
    if (n < 0 || (size_t)n >= cap) {
        buf[0] = '\0';
    }
}

int ipc_lab_keep_temp(void)
{
    const char *env = getenv("IPC_LAB_KEEP_TEMP");
    return env != NULL && strcmp(env, "1") == 0;
}

char *ipc_lab_temp_dir(char *buf, size_t cap)
{
    if (cap < 32) {
        errno = EINVAL;
        return NULL;
    }
    memcpy(buf, "/tmp/ipc-lab-XXXXXX", 20);
    return mkdtemp(buf);
}

void ipc_lab_cleanup_temp_dir(const char *dir)
{
    if (dir == NULL || dir[0] == '\0') {
        return;
    }
    if (ipc_lab_keep_temp()) {
        ipc_log("CLEAN", "保留临时目录 %s (IPC_LAB_KEEP_TEMP=1)", dir);
        return;
    }
    DIR *d = opendir(dir);
    if (d != NULL) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
                continue;
            }
            char path[512];
            int n = snprintf(path, sizeof(path), "%s/%s", dir, ent->d_name);
            if (n > 0 && (size_t)n < sizeof(path)) {
                unlink(path);
            }
        }
        closedir(d);
    }
    rmdir(dir);
}

int ipc_lab_now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return -1;
    }
    return (int)((long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

void ipc_lab_sleep_ms(int ms)
{
    if (ms <= 0) {
        return;
    }
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {
        /* retry */
    }
}

int ipc_lab_wait_readable(int fd, int timeout_ms)
{
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int rc;
    do {
        rc = poll(&pfd, 1, timeout_ms);
    } while (rc < 0 && errno == EINTR);
    return rc;
}

ssize_t ipc_lab_read_exact(int fd, void *buf, size_t len)
{
    unsigned char *p = (unsigned char *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = read(fd, p + done, len - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            return (ssize_t)done;
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
}

ssize_t ipc_lab_write_exact(int fd, const void *buf, size_t len)
{
    const unsigned char *p = (const unsigned char *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = write(fd, p + done, len - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        done += (size_t)n;
    }
    return (ssize_t)done;
}

int ipc_lab_set_nonblock(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

int ipc_lab_parse_int(const char *s, int *out)
{
    if (s == NULL || out == NULL) {
        errno = EINVAL;
        return -1;
    }
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < INT32_MIN || v > INT32_MAX) {
        errno = EINVAL;
        return -1;
    }
    *out = (int)v;
    return 0;
}

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/pipes.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define ATOMIC_BLOCK (PIPE_BUF / 2)
#define ATOMIC_COUNT 20

static int child_stream_reader(int fd, size_t expect_total)
{
    unsigned char buf[8192];
    size_t total = 0;
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n == 0) {
            break;
        }
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return 10;
        }
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] != (unsigned char)((total + (size_t)i) % 251)) {
                return 11;
            }
        }
        total += (size_t)n;
    }
    return total == expect_total ? 0 : 12;
}

static int child_atomic_writer(int fd)
{
    unsigned char block[ATOMIC_BLOCK];
    memset(block, 0xC3, sizeof(block));
    (void)ipc_lab_set_nonblock(fd);
    int sent = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 4000;
    while (sent < ATOMIC_COUNT && ipc_lab_now_ms() < deadline) {
        struct pollfd pfd = { .fd = fd, .events = POLLOUT };
        int r = poll(&pfd, 1, 100);
        if (r > 0 && (pfd.revents & POLLOUT)) {
            ssize_t n = write(fd, block, sizeof(block));
            if (n == (ssize_t)sizeof(block)) {
                sent++;
            } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
                return 20;
            }
        }
    }
    return sent == ATOMIC_COUNT ? 0 : 21;
}

static int child_fifo_reader(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 30;
    }
    unsigned char buf[4096];
    size_t total = 0;
    for (;;) {
        ssize_t n = read(fd, buf, sizeof(buf));
        if (n == 0) {
            break;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            return 31;
        }
        for (ssize_t i = 0; i < n; ++i) {
            if (buf[i] != (unsigned char)((total + (size_t)i) % 251)) {
                return 32;
            }
        }
        total += (size_t)n;
    }
    close(fd);
    return total == 20000 ? 0 : 33;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "stream") == 0 && argc >= 5) {
            int fd, total;
            ipc_lab_parse_int(argv[3], &fd);
            ipc_lab_parse_int(argv[4], &total);
            return child_stream_reader(fd, (size_t)total);
        }
        if (strcmp(argv[2], "atomic") == 0) {
            int fd;
            ipc_lab_parse_int(argv[3], &fd);
            return child_atomic_writer(fd);
        }
        if (strcmp(argv[2], "fifo") == 0) {
            return child_fifo_reader(argv[3]);
        }
        return 99;
    }

    ipc_test_begin("M04 pipe / FIFO / PIPE_BUF / EPIPE / splice");
    int p[2] = { -1, -1 };
    int a[2] = { -1, -1 };
    int b[2] = { -1, -1 };
    char dir[64] = { 0 };
    char fifo[128] = { 0 };

    /* 1. Byte stream: 7 / 1000 / 262144 bytes, EOF on writer close. */
    const size_t sizes[3] = { 7, 1000, 262144 };
    size_t total = sizes[0] + sizes[1] + sizes[2];
    IPC_ASSERT(ipc_pipe_open(p, O_CLOEXEC) == 0);
    char fdstr[16], totals[32];
    snprintf(fdstr, sizeof(fdstr), "%d", p[0]);
    snprintf(totals, sizeof(totals), "%zu", total);
    const char *args_stream[] = { fdstr, totals, NULL };
    pid_t pid = ipc_harness_spawn("stream", args_stream, p[0], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    close(p[0]);
    p[0] = -1;
    (void)ipc_lab_set_nonblock(p[1]);
    size_t sent = 0;
    long long deadline = (long long)ipc_lab_now_ms() + 5000;
    for (size_t s = 0; s < 3; ++s) {
        size_t done = 0;
        while (done < sizes[s] && ipc_lab_now_ms() < deadline) {
            struct pollfd pfd = { .fd = p[1], .events = POLLOUT };
            if (poll(&pfd, 1, 100) > 0 && (pfd.revents & (POLLOUT | POLLERR))) {
                size_t chunk = sizes[s] - done;
                if (chunk > 4096) chunk = 4096;
                unsigned char buf[4096];
                for (size_t i = 0; i < chunk; ++i) {
                    buf[i] = (unsigned char)((sent + done + i) % 251);
                }
                ssize_t n = write(p[1], buf, chunk);
                if (n > 0) {
                    done += (size_t)n;
                } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
                    break;
                }
            }
        }
        IPC_ASSERT(done == sizes[s]);
        sent += done;
    }
    close(p[1]);
    p[1] = -1;
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);

    /* 2. PIPE_BUF atomic writes from two concurrent writers to the same pipe. */
    IPC_ASSERT(ipc_pipe_open(a, O_CLOEXEC | O_NONBLOCK) == 0);
    snprintf(fdstr, sizeof(fdstr), "%d", a[1]);
    const char *args_atomic[] = { fdstr, NULL };
    pid = ipc_harness_spawn("atomic", args_atomic, a[1], IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);

    unsigned char parent_block[ATOMIC_BLOCK];
    memset(parent_block, 0x5A, sizeof(parent_block));
    int parent_sent = 0;
    int got_c3 = 0, got_5a = 0;
    int read_bytes = 0, cur_fill = -1;
    int bad_fill = 0;
    deadline = (long long)ipc_lab_now_ms() + 5000;
    while ((got_c3 + got_5a) < ATOMIC_COUNT * 2 && ipc_lab_now_ms() < deadline) {
        if (parent_sent < ATOMIC_COUNT) {
            ssize_t wn = write(a[1], parent_block, sizeof(parent_block));
            if (wn == (ssize_t)sizeof(parent_block)) {
                parent_sent++;
            }
        }
        unsigned char buf[4096];
        ssize_t n = read(a[0], buf, sizeof(buf));
        if (n > 0) {
            for (ssize_t i = 0; i < n; ++i) {
                int fill = (buf[i] == 0xC3) ? 0xC3 : (buf[i] == 0x5A ? 0x5A : -1);
                if (fill == -1) {
                    bad_fill = 1;
                }
                if (cur_fill == -1) {
                    cur_fill = fill;
                }
                if (fill != cur_fill) {
                    cur_fill = -2; /* interleaved within PIPE_BUF -> atomicity violation */
                }
                read_bytes++;
                if (read_bytes == ATOMIC_BLOCK) {
                    if (cur_fill == 0xC3) got_c3++;
                    else if (cur_fill == 0x5A) got_5a++;
                    read_bytes = 0;
                    cur_fill = -1;
                }
            }
        } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
            break;
        }
        if (n <= 0) {
            ipc_lab_sleep_ms(1);
        }
    }
    IPC_ASSERT(parent_sent == ATOMIC_COUNT);
    IPC_ASSERT(bad_fill == 0);
    IPC_ASSERT(got_c3 == ATOMIC_COUNT && got_5a == ATOMIC_COUNT);
    IPC_ASSERT(ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS) == 0);
    close(a[0]); a[0] = -1;
    close(a[1]); a[1] = -1;

    /* 3. EPIPE on pipe with SIGPIPE blocked (pipe has no MSG_NOSIGNAL). */
    sigset_t block, old;
    sigemptyset(&block);
    sigaddset(&block, SIGPIPE);
    IPC_ASSERT(pthread_sigmask(SIG_BLOCK, &block, &old) == 0);
    IPC_ASSERT(pipe2(p, O_CLOEXEC) == 0);
    close(p[0]);
    IPC_ASSERT(write(p[1], "x", 1) == -1 && errno == EPIPE);
    (void)old;
    close(p[1]);
    p[1] = -1;

    /* 4. FIFO dual-process. */
    if (ipc_lab_temp_dir(dir, sizeof(dir)) == NULL) {
        IPC_SKIP("mkdtemp 失败: %s", ipc_last_error_string());
    }
    snprintf(fifo, sizeof(fifo), "%s/data.fifo", dir);
    IPC_ASSERT(ipc_fifo_create(fifo, 0600) == 0);
    const char *args_fifo[] = { fifo, NULL };
    pid = ipc_harness_spawn("fifo", args_fifo, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    int wfd = open(fifo, O_WRONLY | O_CLOEXEC);
    IPC_ASSERT(wfd >= 0);
    unsigned char payload[20000];
    for (size_t i = 0; i < sizeof(payload); ++i) {
        payload[i] = (unsigned char)(i % 251);
    }
    ssize_t wrote = ipc_lab_write_exact(wfd, payload, sizeof(payload));
    IPC_ASSERT_MSG(wrote == (ssize_t)sizeof(payload), "fifo wrote=%zd errno=%s",
                   wrote, ipc_last_error_string());
    close(wfd);
    int fifo_st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(fifo_st == 0, "fifo child status=%d", fifo_st);

    /* 5. splice/tee capability probe. */
    IPC_ASSERT(pipe2(a, O_CLOEXEC) == 0);
    IPC_ASSERT(pipe2(b, O_CLOEXEC) == 0);
    IPC_ASSERT(write(a[1], "splice", 6) == 6);
    ssize_t sp = ipc_pipe_splice_probe(a[0], b[1]);
    ipc_test_note("splice probe=%zd errno=%s", sp, ipc_last_error_string());
    if (sp == 6) {
        char out[16] = { 0 };
        IPC_ASSERT(read(b[0], out, 6) == 6 && memcmp(out, "splice", 6) == 0);
    } else {
        ipc_test_note("splice 不可用，作为 P2 探针跳过");
    }
    close(a[0]); close(a[1]); close(b[0]); close(b[1]);
    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();

cleanup:
    if (p[0] >= 0) close(p[0]);
    if (p[1] >= 0) close(p[1]);
    if (a[0] >= 0) close(a[0]);
    if (a[1] >= 0) close(a[1]);
    if (b[0] >= 0) close(b[0]);
    if (b[1] >= 0) close(b[1]);
    ipc_lab_cleanup_temp_dir(dir);
    return ipc_test_end();
}

/*
 * S1 步骤2 M05: pipe / FIFO 测试（§6）。
 *   - 匿名管道基本读写；O_NONBLOCK 空读/写满 → EAGAIN
 *   - 读端关闭后写 → EPIPE（SIG_IGN 下断言 errno）；默认 SIGPIPE 处置下子进程被终止（141 = 128+13）
 *   - FIFO：mkfifo + 阻塞 open 会合（父子进程）、非阻塞 open 无读端 → ENXIO
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/pipe_fifo.h"
#include "ipc_lab/test.h"

#include <signal.h>
#include <string.h>

static void test_pipe_basic_rw(void)
{
    int fds[2] = {-1, -1};
    const char msg[] = "pipe-payload-跨进程-中文";
    char buf[128];

    IPC_ASSERT(ipc_pipe_create(fds) == 0);
    IPC_ASSERT(ipc_write_full(fds[1], msg, sizeof(msg)) == 0);
    IPC_ASSERT(ipc_read_full(fds[0], buf, sizeof(msg)) == 0);
    IPC_ASSERT(memcmp(buf, msg, sizeof(msg)) == 0);
    close(fds[0]);
    close(fds[1]);
}

static void test_pipe_nonblocking_eagain(void)
{
    int fds[2] = {-1, -1};
    char chunk[4096];
    size_t total = 0;

    IPC_ASSERT(ipc_pipe_create(fds) == 0);
    IPC_ASSERT(ipc_fd_set_nonblocking(fds[0], true) == 0);
    IPC_ASSERT(ipc_fd_set_nonblocking(fds[1], true) == 0);

    errno = 0;
    IPC_ASSERT_MSG(read(fds[0], chunk, sizeof(chunk)) < 0 && errno == EAGAIN,
                   "expected EAGAIN on empty read, got %s", ipc_format_last_errno());

    memset(chunk, 0x5A, sizeof(chunk));
    for (;;) {
        ssize_t n = write(fds[1], chunk, sizeof(chunk));
        if (n < 0) {
            IPC_ASSERT_MSG(errno == EAGAIN, "expected EAGAIN on full pipe, got %s",
                           ipc_format_last_errno());
            break;
        }
        total += (size_t)n;
        IPC_ASSERT(total < (4u << 20)); /* 防失控：64KB 管道缓冲远小于 4MB */
    }
    close(fds[0]);
    close(fds[1]);
}

static void test_pipe_epipe_after_close(void)
{
    int fds[2] = {-1, -1};
    char ch = 'x';
    void (*old)(int);

    IPC_ASSERT(ipc_pipe_create(fds) == 0);
    old = signal(SIGPIPE, SIG_IGN);
    IPC_ASSERT(old != SIG_ERR);
    close(fds[0]);
    fds[0] = -1;
    errno = 0;
    IPC_ASSERT_MSG(write(fds[1], &ch, 1) < 0 && errno == EPIPE,
                   "expected EPIPE, got %s", ipc_format_last_errno());
    (void)signal(SIGPIPE, old);
    close(fds[1]);
}

static void test_pipe_sigpipe_kills_child(void)
{
    char self[IPC_LAB_PATH_MAX];
    char *argv[4];
    ipc_child_process child;
    int code = -1;

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "sigpipe_victim";
    argv[3] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0,
                   "wait failed (errno %s)", ipc_format_last_errno());
    /* 默认 SIGPIPE 处置 → 子进程被信号终止，折算退出码 141 = 128 + 13。 */
    IPC_ASSERT_MSG(code == 141, "child exit=%d (expect 141)", code);
}

static void test_fifo_parent_reader_child_writer(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    char self[IPC_LAB_PATH_MAX];
    char payload[64];
    char buf[128];
    char *argv[6];
    ipc_child_process child;
    int code = -1;
    int rfd = -1;
    size_t len;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "Fifo") == 0);
    snprintf(path, sizeof(path), "%s/probe.fifo", dir);
    snprintf(payload, sizeof(payload), "fifo-%llu", (unsigned long long)ipc_now_ms());
    IPC_ASSERT(ipc_fifo_create(path) == 0);
    len = strlen(payload);

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "fifo_writer";
    argv[3] = path;
    argv[4] = payload;
    argv[5] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    /* 阻塞 open 读端：与子进程阻塞 open 写端会合后双方解除阻塞。 */
    rfd = ipc_fifo_open_reader(path, false);
    IPC_ASSERT_MSG(rfd >= 0, "open reader failed: %s", ipc_format_last_errno());
    if (rfd >= 0) {
        IPC_ASSERT(ipc_read_full(rfd, buf, len) == 0);
        IPC_ASSERT(memcmp(buf, payload, len) == 0);
        close(rfd);
    }
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d errno=%s", code, ipc_format_last_errno());
    IPC_ASSERT(ipc_delete_tree(dir) == 0);
}

static void test_fifo_nonblock_writer_no_reader(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    int fd;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "FifoNB") == 0);
    snprintf(path, sizeof(path), "%s/lonely.fifo", dir);
    IPC_ASSERT(ipc_fifo_create(path) == 0);
    fd = ipc_fifo_open_writer(path, true);
    IPC_ASSERT_MSG(fd < 0 && errno == ENXIO,
                   "expected ENXIO, fd=%d errno=%s", fd, ipc_format_last_errno());
    if (fd >= 0) {
        close(fd);
    }
    IPC_ASSERT(ipc_delete_tree(dir) == 0);
}

static const ipc_test_case g_cases[] = {
    {"pipe_basic_rw", test_pipe_basic_rw},
    {"pipe_nonblocking_eagain", test_pipe_nonblocking_eagain},
    {"pipe_epipe_after_close", test_pipe_epipe_after_close},
    {"pipe_sigpipe_kills_child", test_pipe_sigpipe_kills_child},
    {"fifo_parent_reader_child_writer", test_fifo_parent_reader_child_writer},
    {"fifo_nonblock_writer_no_reader", test_fifo_nonblock_writer_no_reader},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "sigpipe_victim") == 0) {
        int fds[2];
        char ch = 'x';

        if (pipe(fds) != 0) {
            return 2;
        }
        close(fds[0]);
        /* 默认 SIGPIPE 处置：应在本进程内被 SIGPIPE 终止，不得返回。 */
        (void)write(fds[1], &ch, 1);
        return 3;
    }
    if (strcmp(role, "fifo_writer") == 0 && argc >= 5) {
        int fd = ipc_fifo_open_writer(argv[3], false);
        int rc = 0;

        if (fd < 0) {
            return 2;
        }
        if (ipc_write_full(fd, argv[4], strlen(argv[4])) != 0) {
            rc = 3;
        }
        close(fd);
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_pipe_fifo", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

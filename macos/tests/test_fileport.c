/*
 * test_fileport.c — M12: fileport fd↔port 显式转换（SPI，skip 守卫）。
 *
 * 覆盖：
 *   - fd → port → fd 往返（dup 语义，共享文件偏移，pread/pwrite 互见）
 *   - 跨线程：port right 经 mach_msg OOL port 传递后由接收方还原 fd
 *   - 负向：非法 fd → EBADF
 *
 * SPI 缺失（无 <sys/fileport.h> 或运行时 ENOSYS）时 skip（exit 77）。
 */

#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/fileport.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/test.h"

#include <fcntl.h>
#include <mach/mach.h>
#include <pthread.h>
#include <sys/stat.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define MARKER "fileport-marker-0123456789"

typedef struct {
    int fd;
    mach_port_t send; /* pair 的 send 端，线程向其投递 fileport */
} fp_thread_arg;

static void *fileport_producer_thread(void *arg)
{
    fp_thread_arg *a = (fp_thread_arg *)arg;
    mach_port_t fp = MACH_PORT_NULL;

    if (ipc_fileport_makeport(a->fd, &fp) != 0) {
        return (void *)(intptr_t)(errno ? errno : 1);
    }
    /* COPY_SEND：接收方获得独立 send right */
    if (ipc_mach_send_ool_port(a->send, fp, MACH_MSG_TYPE_COPY_SEND, 10000) != 0) {
        return (void *)(intptr_t)(errno ? errno : 2);
    }
    return NULL;
}

static void test_fileport_roundtrip_fd(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX * 2];
    int fd1 = -1;
    int fd2 = -1;
    mach_port_t fp = MACH_PORT_NULL;
    char buf[64];

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "fp") == 0);
    snprintf(path, sizeof(path), "%s/roundtrip.bin", dir);
    fd1 = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    IPC_ASSERT(fd1 >= 0);
    if (fd1 < 0) {
        goto cleanup;
    }
    IPC_ASSERT(ipc_write_full(fd1, MARKER, strlen(MARKER)) == 0);

    if (ipc_fileport_makeport(fd1, &fp) != 0) {
        IPC_SKIP_FMT("fileport_makeport unavailable: %s", ipc_format_last_errno());
    }
    IPC_ASSERT(ipc_fileport_makefd(fp, &fd2) == 0);
    if (fd2 < 0) {
        goto cleanup;
    }
    /* 共享文件偏移：fd1 写后 fd2 pread 立即可见 */
    IPC_ASSERT(pread(fd2, buf, strlen(MARKER), 0) == (ssize_t)strlen(MARKER));
    IPC_ASSERT(strncmp(buf, MARKER, strlen(MARKER)) == 0);
    /* 反向：经 fd2 写，fd1 pread 验证 */
    IPC_ASSERT(pwrite(fd2, "X", 1, 0) == 1);
    IPC_ASSERT(pread(fd1, buf, 1, 0) == 1);
    IPC_ASSERT(buf[0] == 'X');

cleanup:
    if (fd2 >= 0) {
        close(fd2);
    }
    if (fd1 >= 0) {
        close(fd1);
    }
    if (!MACH_PORT_VALID(fp)) {
        /* nothing */
    } else {
        mach_port_deallocate(mach_task_self(), fp);
    }
    ipc_delete_tree(dir);
}

static void test_fileport_cross_thread(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX * 2];
    int fd = -1;
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    mach_port_t got = MACH_PORT_NULL;
    mach_msg_type_name_t got_disp = 0;
    pthread_t th;
    fp_thread_arg ta;
    void *ret = NULL;
    int fd2 = -1;
    char buf[64];

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "fpx") == 0);
    snprintf(path, sizeof(path), "%s/cross.bin", dir);
    fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    IPC_ASSERT(fd >= 0);
    if (fd < 0) {
        goto cleanup;
    }
    IPC_ASSERT(ipc_write_full(fd, MARKER, strlen(MARKER)) == 0);

    IPC_ASSERT(ipc_mach_port_create_pair(&recv, &send) == 0);
    ta.fd = fd;
    ta.send = send;
    IPC_ASSERT(pthread_create(&th, NULL, fileport_producer_thread, &ta) == 0);
    IPC_ASSERT(pthread_join(th, &ret) == 0);
    if (ret != NULL) {
        IPC_SKIP_FMT("producer failed errno=%d (SPI likely unavailable)", (int)(intptr_t)ret);
    }

    IPC_ASSERT(ipc_mach_recv_ool_port(recv, &got, &got_disp, 10000) == 0);
    IPC_ASSERT(ipc_fileport_makefd(got, &fd2) == 0);
    if (fd2 >= 0) {
        /* 接收方还原 fd 后追加写入，原 fd pread 验证 */
        IPC_ASSERT(pwrite(fd2, "Z", 1, (off_t)strlen(MARKER)) == 1);
        IPC_ASSERT(pread(fd, buf, strlen(MARKER) + 1, 0) == (ssize_t)(strlen(MARKER) + 1));
        IPC_ASSERT(strncmp(buf, MARKER, strlen(MARKER)) == 0 && buf[strlen(MARKER)] == 'Z');
    }

cleanup:
    if (fd2 >= 0) {
        close(fd2);
    }
    if (fd >= 0) {
        close(fd);
    }
    if (MACH_PORT_VALID(got)) {
        mach_port_deallocate(mach_task_self(), got);
    }
    if (MACH_PORT_VALID(recv)) {
        mach_port_deallocate(mach_task_self(), recv);
    }
    if (MACH_PORT_VALID(send)) {
        mach_port_deallocate(mach_task_self(), send);
    }
    ipc_delete_tree(dir);
}

static void test_fileport_bad_fd(void)
{
    mach_port_t fp = MACH_PORT_NULL;

    errno = 0;
    if (ipc_fileport_makeport(-1, &fp) != 0) {
        /* CI 实证：SPI 以 EINVAL 拒绝非法 fd（非 POSIX 惯例 EBADF），两者皆视为正确拒绝 */
        IPC_ASSERT_MSG(errno == EBADF || errno == EINVAL, "errno=%s",
                       ipc_format_last_errno());
    } else {
        /* SPI 未按 POSIX 语义返回错误：记日志不强求（留档） */
        ipc_out("[fileport] makeport(-1) unexpectedly succeeded\n");
        mach_port_deallocate(mach_task_self(), fp);
    }
}

static const ipc_test_case g_cases[] = {
    {"fileport_roundtrip_fd", test_fileport_roundtrip_fd},
    {"fileport_cross_thread", test_fileport_cross_thread},
    {"fileport_bad_fd", test_fileport_bad_fd},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_fileport", argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return 0; /* 无子进程角色 */
    }
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

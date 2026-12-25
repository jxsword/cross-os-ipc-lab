/*
 * S1 步骤3 M10b: 负向能力探针测试（固化调研档问题清单中的平台差异事实）。
 * 编译期契约（#if/#error，文件顶部）+ 运行时探针（ipc_probe_*，单进程断言）：
 *   - __has_include(<mqueue.h>) == 0（问题 #1）
 *   - sem_init 返回 ENOSYS（问题 #1）
 *   - SO_PEERCRED 宏不存在（问题 #2）
 *   - LOCAL_PEERCRED / LOCAL_PEERPID 存在；LOCAL_PEEREID/unpcbid 不存在（问题 #2 实证）
 *   - AF_UNIX 抽象命名空间不可用（问题 #2 补充）
 *   - mach/error.h 定义 MACH_SEND_Q_FULL（问题 #13 定夺证据之一）
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/probes.h"
#include "ipc_lab/posix_shm.h"
#include "ipc_lab/test.h"

#include <mach/mach.h>
#include <mach/error.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

/* --- 编译期负向/正向契约 --- */
#if __has_include(<mqueue.h>)
#error "contract: macOS must NOT provide <mqueue.h> (docs issue #1)"
#endif
#ifdef SO_PEERCRED
#error "contract: macOS must NOT define SO_PEERCRED (docs issue #2)"
#endif
#ifndef LOCAL_PEERCRED
#error "contract: macOS must define LOCAL_PEERCRED"
#endif
#ifndef LOCAL_PEERPID
#error "contract: macOS must define LOCAL_PEERPID (SDK 26 evidence)"
#endif
/* 问题 #13：MACH_SEND_Q_FULL / MACH_SEND_WOULD_BLOCK 的存在性与取值由探针实证记录（不以 #error 阻断）。 */

static void test_probe_no_posix_mq(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_no_posix_mq(&r);
    ipc_out("[PROBE] %s: available=%d err=%d detail=%s\n", r.name, (int)r.available, r.err, r.detail);
    IPC_ASSERT(r.available == false);
    IPC_ASSERT(r.detail[0] != '\0');
}

static void test_probe_sem_init_enosys(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_sem_init_enosys(&r);
    ipc_out("[PROBE] %s: available=%d err=%d detail=%s\n", r.name, (int)r.available, r.err, r.detail);
    IPC_ASSERT(r.available == false);
    IPC_ASSERT(r.err == ENOSYS);
}

static void test_probe_local_peercred(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_local_peercred(&r);
    ipc_out("[PROBE] %s: available=%d err=%d detail=%s\n", r.name, (int)r.available, r.err, r.detail);
    IPC_ASSERT(r.available == true);
}

static void test_probe_no_so_peercred(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_no_so_peercred(&r);
    ipc_out("[PROBE] %s: available=%d err=%d detail=%s\n", r.name, (int)r.available, r.err, r.detail);
    IPC_ASSERT(r.available == false);
}

static void test_probe_no_abstract_unix(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_no_abstract_unix(&r);
    ipc_out("[PROBE] %s: available=%d err=%d detail=%s\n", r.name, (int)r.available, r.err, r.detail);
    IPC_ASSERT(r.available == false);
}

static void test_probe_mach_send_error_codes(void)
{
    ipc_probe_result r;

    memset(&r, 0, sizeof(r));
    ipc_probe_mach_send_error_codes(&r);
    ipc_out("[PROBE] %s: available=%d detail=%s\n", r.name, (int)r.available, r.detail);
    IPC_ASSERT(r.available == true);
    IPC_ASSERT(r.detail[0] != '\0');
}

static const ipc_test_case g_cases[] = {
    {"probe_no_posix_mq", test_probe_no_posix_mq},
    {"probe_sem_init_enosys", test_probe_sem_init_enosys},
    {"probe_local_peercred", test_probe_local_peercred},
    {"probe_no_so_peercred", test_probe_no_so_peercred},
    {"probe_no_abstract_unix", test_probe_no_abstract_unix},
    {"probe_mach_send_error_codes", test_probe_mach_send_error_codes},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_probes", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

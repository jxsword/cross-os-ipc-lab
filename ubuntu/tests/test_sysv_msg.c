#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/sysv_msg.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/msg.h>

static int child_sender(int msqid)
{
    if (ipc_sysv_msg_send(msqid, 2, "T2", 2, 0) != 0) return 10;
    if (ipc_sysv_msg_send(msqid, 1, "T1-A", 4, 0) != 0) return 11;
    if (ipc_sysv_msg_send(msqid, 1, "T1-B", 4, 0) != 0) return 12;
    char block[4000];
    memset(block, 'Q', sizeof(block));
    for (int i = 0; i < 4; ++i) {
        block[0] = (char)('A' + i);
        if (ipc_sysv_msg_send(msqid, 3, block, sizeof(block), IPC_NOWAIT) != 0) {
            return 13;
        }
    }
    /* 16000 bytes queued; msgmnb=16384, so next IPC_NOWAIT send must fail EAGAIN. */
    if (ipc_sysv_msg_send(msqid, 3, block, sizeof(block), IPC_NOWAIT) != -1 ||
        errno != EAGAIN) {
        ipc_log("CHILD", "背压测试失败 errno=%s", ipc_last_error_string());
        return 14;
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 4 && strcmp(argv[1], "--child") == 0 &&
        strcmp(argv[2], "sender") == 0) {
        int id;
        ipc_lab_parse_int(argv[3], &id);
        return child_sender(id);
    }

    ipc_test_begin("M05 System V message queue");
    int msqid = -1;
    msqid = ipc_sysv_msg_create(IPC_PRIVATE);
    if (msqid < 0) {
        IPC_SKIP("msgget 不可用: %s", ipc_last_error_string());
    }
    char idstr[32];
    snprintf(idstr, sizeof(idstr), "%d", msqid);
    const char *args[] = { idstr, NULL };
    pid_t pid = ipc_harness_spawn("sender", args, -1, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT(pid > 0);
    int st = ipc_harness_wait(pid, IPC_LAB_TIMEOUT_MS);
    IPC_ASSERT_MSG(st == 0, "sender child status=%d", st);

    char buf[4096];
    long mtype = 0;
    ssize_t n = ipc_sysv_msg_recv(msqid, 1, buf, sizeof(buf), IPC_NOWAIT, &mtype);
    IPC_ASSERT(n == 4 && mtype == 1 && memcmp(buf, "T1-A", 4) == 0);
    n = ipc_sysv_msg_recv(msqid, 1, buf, sizeof(buf), IPC_NOWAIT, &mtype);
    IPC_ASSERT(n == 4 && mtype == 1 && memcmp(buf, "T1-B", 4) == 0);
    n = ipc_sysv_msg_recv(msqid, -100, buf, sizeof(buf), IPC_NOWAIT, &mtype);
    IPC_ASSERT(n == 2 && mtype == 2 && memcmp(buf, "T2", 2) == 0);
    for (int i = 0; i < 4; ++i) {
        n = ipc_sysv_msg_recv(msqid, 3, buf, sizeof(buf), IPC_NOWAIT, &mtype);
        IPC_ASSERT(n == 4000 && mtype == 3 && buf[0] == (char)('A' + i));
    }
    IPC_ASSERT_ERRNO(ipc_sysv_msg_recv(msqid, 0, buf, sizeof(buf), IPC_NOWAIT, NULL), ENOMSG);
    IPC_ASSERT(ipc_sysv_msg_remove(msqid) == 0);
    return ipc_test_end();

cleanup:
    if (msqid >= 0) (void)ipc_sysv_msg_remove(msqid);
    return ipc_test_end();
}

/*
 * test_pasteboard.c — M15: Pasteboard C API（私有唯一剪贴板写读）。
 * 失败（Carbon/HIToolbox headless 限制）→ skip 留档。
 */

#include "ipc_lab/common.h"
#include "ipc_lab/pasteboard.h"
#include "ipc_lab/test.h"

#include <string.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

static void test_pb_write_read_unique(void)
{
    PasteboardRef pb = NULL;
    char buf[128];
    unsigned long seq0;
    int st;

    st = ipc_pb_create_unique(&pb);
    if (st != 0 || pb == NULL) {
        IPC_SKIP_FMT("PasteboardCreate(kPasteboardUnique) failed: %d", st);
    }
    seq0 = ipc_pb_sequence(pb);

    st = ipc_pb_write_text(pb, "pasteboard-hello-42");
    if (st != 0) {
        CFRelease(pb);
        IPC_SKIP_FMT("Pasteboard write failed: %d", st);
    }
    st = ipc_pb_read_text(pb, buf, sizeof(buf));
    if (st != 0) {
        CFRelease(pb);
        IPC_SKIP_FMT("Pasteboard read failed: %d", st);
    }
    IPC_ASSERT_MSG(strcmp(buf, "pasteboard-hello-42") == 0, "read back: %s", buf);

    /* 第二次写后 change sequence 前进 */
    st = ipc_pb_write_text(pb, "second");
    IPC_ASSERT(st == 0);
    IPC_ASSERT(ipc_pb_sequence(pb) != seq0);

    CFRelease(pb);
}

static const ipc_test_case g_cases[] = {
    {"pb_write_read_unique", test_pb_write_read_unique},
};

int main(int argc, char **argv)
{
    ipc_test_init("test_pasteboard", argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return 0; /* 无子进程角色 */
    }
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

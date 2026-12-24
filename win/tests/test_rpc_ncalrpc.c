#include "ipc_lab/harness.h"
#include "ipc_lab/rpc_ipc.h"
#include "ipc_lab/test.h"
#include "ipc_lab/error.h"

#include <rpc.h>

static int child_server(const wchar_t *endpoint)
{
    return ipc_rpc_server_run(endpoint);
}

static void test_rpc_add(void)
{
    wchar_t endpoint[64];
    wchar_t args[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD exit_code = 0;
    BOOL bound = FALSE;
    int sum = -1;
    unsigned long exc = 0;
    int attempt;
    int call_ok = 0;

    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), L"IPCLabRPC");
    swprintf(args, IPC_ARRAYSIZE(args), L"--child server %ls", endpoint);

    ZeroMemory(&child, sizeof(child));
    if (!ipc_child_spawn(NULL, args, NULL, 0, &child, &err)) {
        IPC_ASSERT_MSG(FALSE, "spawn failed: %lu", (unsigned long)err);
        return;
    }

    for (attempt = 0; attempt < 100; attempt++) {
        if (!bound) {
            DWORD berr = 0;
            if (!ipc_rpc_bind_client(endpoint, &berr)) {
                Sleep(50);
                continue;
            }
            bound = TRUE;
        }
        exc = 0;
        sum = -1;
        RpcTryExcept
        {
            sum = RpcAdd(19, 23);
        }
        RpcExcept(1)
        {
            exc = RpcExceptionCode();
        }
        RpcEndExcept
        if (exc == 0 && sum == 42) {
            call_ok = 1;
            break;
        }
        Sleep(50);
    }

    if (!call_ok) {
        ipc_out("rpc: call never succeeded; last exception=%lu (%ls) sum=%d\n",
                exc, ipc_format_rpc((unsigned)exc), sum);
    }
    IPC_ASSERT(call_ok == 1);
    IPC_ASSERT(sum == 42);

    /* Ask the server to stop listening and exit cleanly. */
    IPC_ASSERT(ipc_rpc_request_stop() == TRUE);
    ipc_rpc_unbind_client();
    bound = FALSE;

    if (!ipc_child_wait(&child, 5000, &exit_code, &err)) {
        IPC_ASSERT_MSG(FALSE, "server child did not exit: err=%lu", (unsigned long)err);
    } else {
        IPC_ASSERT_MSG(exit_code == 0, "server exit code=%lu", (unsigned long)exit_code);
    }
    ipc_child_close(&child);
    IPC_UNUSED(bound);
}

static const ipc_test_case g_cases[] = {
    {"rpc_add_ncalrpc", test_rpc_add},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 4 && wcscmp(argv[1], L"--child") == 0) {
        if (wcscmp(argv[2], L"server") == 0) {
            return child_server(argv[3]);
        }
        ipc_out("unknown child role\n");
        return 2;
    }
    ipc_test_init("test_rpc_ncalrpc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

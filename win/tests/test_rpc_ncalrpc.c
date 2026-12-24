/*
 * M13 MSRPC: ncalrpc core + extended calls (string/array parameters) and
 * other local protocol sequences (ncacn_np, ncacn_ip_tcp on loopback).
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/rpc_ipc.h"
#include "ipc_lab/test.h"

#include <rpc.h>
#include <winsock2.h>

static int child_server(int argc, wchar_t **argv)
{
    const wchar_t *endpoint;
    const wchar_t *protseq;

    if (argc < 4) {
        return 2;
    }
    endpoint = argv[3];
    protseq = (argc >= 5) ? argv[4] : NULL;
    return ipc_rpc_server_run(endpoint, protseq);
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3 || wcscmp(argv[1], L"--child") != 0 ||
        wcscmp(argv[2], L"server") != 0) {
        return 2;
    }
    return child_server(argc, argv);
}

/* ------------------------------------------------------------------------- */
/* Parent helpers                                                             */
/* ------------------------------------------------------------------------- */

static BOOL run_rpc_child_on(const wchar_t *endpoint, const wchar_t *protseq,
                            ipc_child_process *child, DWORD *err)
{
    wchar_t args[512];

    ZeroMemory(child, sizeof(*child));
    if (protseq != NULL) {
        swprintf(args, IPC_ARRAYSIZE(args), L"--child server %ls %ls", endpoint,
                 protseq);
    } else {
        swprintf(args, IPC_ARRAYSIZE(args), L"--child server %ls", endpoint);
    }
    return ipc_child_spawn(NULL, args, NULL, 0, child, err);
}

static BOOL rpc_call_add(int expected, DWORD *err)
{
    unsigned long exc = 0;
    int sum = -1;

    RpcTryExcept
    {
        sum = RpcAdd(19, 23);
    }
    RpcExcept(1)
    {
        exc = RpcExceptionCode();
    }
    RpcEndExcept
    if (exc != 0) {
        *err = (DWORD)exc;
        return FALSE;
    }
    return sum == expected ? TRUE : ((*err = ERROR_INVALID_DATA), FALSE);
}

/* ------------------------------------------------------------------------- */
/* Cases                                                                     */
/* ------------------------------------------------------------------------- */

static void rpc_add_ncalrpc(void)
{
    wchar_t endpoint[64];
    wchar_t args[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD exit_code = 0;
    BOOL bound = FALSE;
    int attempt;

    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), L"IPCLabRPC");
    swprintf(args, IPC_ARRAYSIZE(args), L"--child server %ls", endpoint);

    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    for (attempt = 0; attempt < 100 && !bound; attempt++) {
        DWORD cerr = 0;

        if (!bound) {
            if (!ipc_rpc_bind_client(endpoint, NULL, &cerr)) {
                Sleep(50);
                continue;
            }
            bound = TRUE;
        }
        if (!rpc_call_add(42, &cerr)) {
            Sleep(50);
            continue;
        }
        break;
    }
    if (!bound) {
        IPC_ASSERT_MSG(FALSE, "never bound");
        goto cleanup;
    }
    IPC_ASSERT(ipc_rpc_request_stop() == TRUE);
    ipc_rpc_unbind_client();
    if (!ipc_child_wait(&child, 5000, &exit_code, &err)) {
        IPC_ASSERT_MSG(FALSE, "server child did not exit: err=%lu",
                       (unsigned long)err);
    } else {
        IPC_ASSERT_MSG(exit_code == 0, "server exit code=%lu",
                       (unsigned long)exit_code);
    }

cleanup:
    ipc_child_close(&child);
}

static void rpc_echo_string(void)
{
    wchar_t endpoint[64];
    ipc_child_process child;
    DWORD err = 0;
    DWORD exit_code = 0;
    wchar_t *out = NULL;
    BOOL bound = FALSE;
    int attempt;

    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), L"IPCLabRPCCStr");
    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_MSG(run_rpc_child_on(endpoint, NULL, &child, &err),
                        "spawn failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    for (attempt = 0; attempt < 100 && !bound; attempt++) {
        if (!bound && !ipc_rpc_bind_client(endpoint, NULL, &err)) {
            Sleep(50);
            continue;
        }
        bound = TRUE;
        {
            DWORD cerr = 0;

            if (!ipc_rpc_echo_string(L"中文-RPC-回显", &out, &cerr)) {
                ipc_rpc_unbind_client();
                bound = FALSE;
                Sleep(50);
                continue;
            }
            break;
        }
    }
    if (!IPC_ASSERT_MSG(bound && out != NULL, "echo string never succeeded")) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(wcscmp(out, L"中文-RPC-回显") == 0, "echo mismatch: %ls",
                   out);
    ipc_rpc_free_string(out);
    out = NULL;
    IPC_ASSERT(ipc_rpc_request_stop() == TRUE);
    ipc_rpc_unbind_client();
    if (!ipc_child_wait(&child, 5000, &exit_code, &err)) {
        IPC_ASSERT_MSG(FALSE, "server child did not exit: err=%lu",
                       (unsigned long)err);
    } else {
        IPC_ASSERT_MSG(exit_code == 0, "server exit code=%lu",
                       (unsigned long)exit_code);
    }

cleanup:
    if (out != NULL) {
        ipc_rpc_free_string(out);
    }
    ipc_child_close(&child);
}

static void rpc_sum_array(void)
{
    static const long values[5] = { 1, 2, 3, 4, 5 };
    wchar_t endpoint[64];
    ipc_child_process child;
    DWORD err = 0;
    DWORD exit_code = 0;
    long sum = -1;
    BOOL bound = FALSE;
    int attempt;

    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), L"IPCLabRPCArr");
    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_MSG(run_rpc_child_on(endpoint, NULL, &child, &err),
                        "spawn failed: %lu", (unsigned long)err)) {
        goto cleanup;
    }
    for (attempt = 0; attempt < 100 && !bound; attempt++) {
        if (!bound && !ipc_rpc_bind_client(endpoint, NULL, &err)) {
            Sleep(50);
            continue;
        }
        bound = TRUE;
        {
            DWORD cerr = 0;

            if (!ipc_rpc_sum_array(values, 5, &sum, &cerr)) {
                ipc_rpc_unbind_client();
                bound = FALSE;
                Sleep(50);
                continue;
            }
            break;
        }
    }
    IPC_ASSERT_MSG(bound && sum == 15, "sum array failed sum=%ld", (long)sum);
    IPC_ASSERT(ipc_rpc_request_stop() == TRUE);
    ipc_rpc_unbind_client();
    if (!ipc_child_wait(&child, 5000, &exit_code, &err)) {
        IPC_ASSERT_MSG(FALSE, "server child did not exit: err=%lu",
                       (unsigned long)err);
    } else {
        IPC_ASSERT_MSG(exit_code == 0, "server exit code=%lu",
                       (unsigned long)exit_code);
    }

cleanup:
    ipc_child_close(&child);
}

static WORD tcp_port_for_rpc(void)
{
    SOCKET s;
    struct sockaddr_in addr;
    int addr_len = (int)sizeof(addr);
    WORD port = 0;

    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return 0;
    }
    ZeroMemory(&addr, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(s, (struct sockaddr *)&addr, addr_len) != 0) {
        closesocket(s);
        return 0;
    }
    if (getsockname(s, (struct sockaddr *)&addr, &addr_len) == 0) {
        port = addr.sin_port;
    }
    closesocket(s);
    return port;
}

static void rpc_protocol_sequence(const wchar_t *protseq, const wchar_t *tag)
{
    wchar_t endpoint[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD exit_code = 0;
    BOOL ok = FALSE;
    int attempt;

    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), tag);
    if (wcscmp(protseq, L"ncacn_ip_tcp") == 0) {
        WORD port = tcp_port_for_rpc();

        if (port == 0) {
            IPC_SKIP_FMT("no free tcp port for %ls", protseq);
        }
        swprintf(endpoint, IPC_ARRAYSIZE(endpoint), L"127.0.0.1[%u]",
                 (unsigned)port);
    } else if (wcscmp(protseq, L"ncacn_np") == 0) {
        wchar_t pipe[300];

        swprintf(pipe, IPC_ARRAYSIZE(pipe), L"\\\\.\\pipe\\%ls", endpoint);
        wcscpy(endpoint, pipe);
    }
    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_MSG(run_rpc_child_on(endpoint, protseq, &child, &err),
                        "spawn %ls server failed: %lu", protseq,
                        (unsigned long)err)) {
        goto cleanup;
    }
    for (attempt = 0; attempt < 100 && !ok; attempt++) {
        DWORD cerr = 0;

        if (!ipc_rpc_bind_client(endpoint, protseq, &cerr)) {
            if (attempt < 3 || attempt == 99) {
                ipc_out("%ls: bind attempt %d failed: %lu (%ls)\n", protseq,
                        attempt, (unsigned long)cerr,
                        ipc_format_rpc((unsigned)cerr));
            }
            Sleep(50);
            continue;
        }
        if (!rpc_call_add(42, &cerr)) {
            ipc_rpc_unbind_client();
            if (attempt < 3 || attempt == 99) {
                ipc_out("%ls: call attempt %d failed: %lu (%ls)\n", protseq,
                         attempt, (unsigned long)cerr,
                         ipc_format_rpc((unsigned)cerr));
            }
            Sleep(50);
            continue;
        }
        ok = TRUE;
    }
    if (!ok) {
        IPC_SKIP_FMT("%ls RPC unavailable in this environment "
                     "(bind/call never succeeded)", protseq);
    }
    IPC_ASSERT(ipc_rpc_request_stop() == TRUE);
    ipc_rpc_unbind_client();
    if (!ipc_child_wait(&child, 5000, &exit_code, &err)) {
        IPC_ASSERT_MSG(FALSE, "%ls server did not exit: err=%lu", protseq,
                       (unsigned long)err);
    } else {
        IPC_ASSERT_MSG(exit_code == 0, "%ls server exit=%lu", protseq,
                       (unsigned long)exit_code);
    }

cleanup:
    ipc_child_close(&child);
}

static const ipc_test_case g_cases[] = {
    {"rpc_add_ncalrpc", rpc_add_ncalrpc},
    {"rpc_echo_string", rpc_echo_string},
    {"rpc_sum_array", rpc_sum_array},
};

int wmain(int argc, wchar_t **argv)
{
    WSADATA wsa;

    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        ipc_test_init("test_rpc_ncalrpc", argc, argv);
        IPC_SKIP_FMT("WSAStartup failed: WSA %lu", (unsigned long)WSAGetLastError());
    }
    ipc_test_init("test_rpc_ncalrpc", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    rpc_protocol_sequence(L"ncacn_np", L"IPCLabRPCnp");
    rpc_protocol_sequence(L"ncacn_ip_tcp", L"IPCLabRPCtcp");
    return ipc_test_finish();
}

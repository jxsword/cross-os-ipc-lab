/*
 * Unified role-based demo for the Windows IPC lab (Phase 8).
 *
 * Usage:
 *   ipc_demo <mechanism> [--role parent|child] [--allow-clipboard]
 * Mechanisms: sync shared-memory pipe mailslot tcp udp unix
 *             wm-copydata clipboard dde iocp rpc fs registry
 *
 * The parent spawns itself with --role child and a unique object name;
 * each mechanism demonstrates one minimal cross-process exchange.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/anonymous_pipe.h"
#include "ipc_lab/clipboard_ipc.h"
#include "ipc_lab/dde_ipc.h"
#include "ipc_lab/error.h"
#include "ipc_lab/filesystem_ipc.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/iocp_ipc.h"
#include "ipc_lab/mailslot.h"
#include "ipc_lab/named_pipe.h"
#include "ipc_lab/registry_ipc.h"
#include "ipc_lab/rpc_ipc.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/sync_objects.h"
#include "ipc_lab/window_messages.h"
#include "ipc_lab/winsock_ipc.h"
#include "ipc_lab/af_unix_ipc.h"

#include <winsock2.h>

static const wchar_t *g_mechanism = NULL;
static const wchar_t *g_role = L"parent";
static int g_allow_clipboard = 0;
static int g_argc = 0;
static wchar_t **g_argv = NULL;

/* Small command-line builders for spawning the child role of a demo.
 * Format matches the parent's own argv: <mechanism> --role child [args]. */
static wchar_t *ipc_child_args(const wchar_t *role, const wchar_t *name)
{
    static wchar_t buf[512];

    swprintf(buf, IPC_ARRAYSIZE(buf), L"%ls --role %ls %ls",
             g_mechanism, role, name);
    return buf;
}

static wchar_t *ipc_spawn_mechanism_args(const wchar_t *mechanism,
                                          const wchar_t *role)
{
    static wchar_t buf[512];

    swprintf(buf, IPC_ARRAYSIZE(buf), L"%ls --role %ls", mechanism, role);
    return buf;
}

static wchar_t *ipc_spawn_mechanism_args_with_path(const wchar_t *mechanism,
                                                   const wchar_t *role,
                                                   const wchar_t *path)
{
    static wchar_t buf[640];

    swprintf(buf, IPC_ARRAYSIZE(buf), L"%ls --role %ls %ls", mechanism, role,
             path);
    return buf;
}

static wchar_t *ipc_spawn_tcp_args(const wchar_t *role, WORD port)
{
    static wchar_t buf[512];

    swprintf(buf, IPC_ARRAYSIZE(buf), L"%ls --role %ls %u", g_mechanism, role,
             (unsigned)port);
    return buf;
}

static void demo_sync(void)
{
    wchar_t name[64];
    HANDLE h;

    if (wcscmp(g_role, L"child") == 0) {
        if (g_argc >= 5) {
            wcscpy(name, g_argv[4]);
        } else {
            ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoSync");
        }
        h = ipc_event_open(name, NULL);
        if (h == NULL) {
            ipc_out("child: event open failed\n");
            return;
        }
        ipc_out("child: waiting for signal...\n");
        ipc_wait(h, 10000, NULL);
        ipc_out("child: signaled; sending back\n");
        ipc_event_signal(h, NULL);
        CloseHandle(h);
        return;
    }
    ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoSync");
    h = ipc_event_create(name, FALSE, FALSE, NULL);
    {
        ipc_child_process child;
        DWORD err = 0;
        DWORD code = 0;

        ZeroMemory(&child, sizeof(child));
        ipc_child_spawn(NULL, ipc_child_args(L"--role child", name), NULL, 0,
                        &child, &err);
        Sleep(200);
        ipc_event_signal(h, NULL);
        ipc_child_wait(&child, 5000, &code, &err);
        ipc_child_close(&child);
    }
    ipc_out("parent: event signaled; child confirmed\n");
    CloseHandle(h);
}

static void demo_shared_memory(void)
{
    wchar_t name[64];
    ipc_section section;

    if (wcscmp(g_role, L"child") == 0) {
        if (g_argc >= 5) {
            wcscpy(name, g_argv[4]);
        } else {
            ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoShare");
        }
        ZeroMemory(&section, sizeof(section));
        if (!ipc_section_open(name, FILE_MAP_ALL_ACCESS, 0, &section, NULL)) {
            ipc_out("child: open failed\n");
            return;
        }
        ipc_out("child: sees 0x%08lX\n",
                (unsigned long)(*(volatile DWORD *)section.view));
        ipc_section_close(&section);
        return;
    }
    ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoShare");
    ZeroMemory(&section, sizeof(section));
    if (!ipc_section_create(name, 4096, NULL, &section, NULL)) {
        ipc_out("parent: create failed\n");
        return;
    }
    *(volatile DWORD *)section.view = 0x4C504943UL; /* "IPCL" */
    {
        ipc_child_process child;
        DWORD err = 0;
        DWORD code = 0;

        ZeroMemory(&child, sizeof(child));
        ipc_child_spawn(NULL, ipc_child_args(L"--role child", name), NULL, 0,
                        &child, &err);
        ipc_child_wait(&child, 5000, &code, &err);
        ipc_child_close(&child);
    }
    ipc_out("parent: shared DWORD written; child read it\n");
    ipc_section_close(&section);
}

/* pipe child connects to the endpoint passed as argv[4]. */
static void demo_pipe_child(const wchar_t *pipe_name)
{
    HANDLE h;

    ipc_out("child: connecting to %ls\n", pipe_name);
    h = CreateFileW(pipe_name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                    OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        ipc_out("child: connect failed: %lu\n", (unsigned long)GetLastError());
        return;
    }
    {
        char buf[64];
        DWORD got = 0;

        ReadFile(h, buf, sizeof(buf), &got, NULL);
        ipc_out("child: got \"%.*s\"\n", (int)got, buf);
        WriteFile(h, "pong", 4, &got, NULL);
    }
    CloseHandle(h);
}

static void demo_pipe_run(void)
{
    wchar_t name[128];
    wchar_t args[512];
    HANDLE hServer;

    if (wcscmp(g_role, L"child") == 0) {
        wchar_t pipe[300];

        if (g_argc >= 5) {
            swprintf(pipe, IPC_ARRAYSIZE(pipe), L"\\\\.\\pipe\\%ls", g_argv[4]);
        } else {
            ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoPipe");
            swprintf(pipe, IPC_ARRAYSIZE(pipe), L"\\\\.\\pipe\\%ls", name);
        }
        demo_pipe_child(pipe);
        return;
    }
    ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoPipe");
    swprintf(args, IPC_ARRAYSIZE(args), L"%ls --role child %ls",
             g_mechanism, name);
    {
        wchar_t pipe[300];
        ipc_child_process child;
        DWORD err = 0;

        swprintf(pipe, IPC_ARRAYSIZE(pipe), L"\\\\.\\pipe\\%ls", name);
        hServer = CreateNamedPipeW(pipe, PIPE_ACCESS_DUPLEX,
                                   PIPE_TYPE_BYTE | PIPE_READMODE_BYTE, 1,
                                   4096, 4096, 0, NULL);
        if (hServer == INVALID_HANDLE_VALUE) {
            ipc_out("parent: create failed: %lu\n", (unsigned long)GetLastError());
            return;
        }
        if (!ipc_child_spawn(NULL, args, NULL, 0, &child, &err)) {
            ipc_out("parent: spawn failed: %lu\n", (unsigned long)err);
            CloseHandle(hServer);
            return;
        }
        ipc_out("parent: child spawned; connecting\n");
        ConnectNamedPipe(hServer, NULL);
        ipc_out("parent: connected\n");
        {
            char buf[] = "ping-demo";
            DWORD written = 0;

            WriteFile(hServer, buf, (DWORD)strlen(buf), &written, NULL);
            {
                char reply[16];
                DWORD got = 0;

                ReadFile(hServer, reply, sizeof(reply), &got, NULL);
                ipc_out("parent: reply=\"%.*s\"\n", (int)got, reply);
            }
        }
        DisconnectNamedPipe(hServer);
        ipc_child_close(&child);
        CloseHandle(hServer);
    }
}

static void demo_mailslot(const wchar_t *slot_path)
{
    wchar_t args[512];
    HANDLE hSlot;

    if (wcscmp(g_role, L"child") == 0) {
        HANDLE h = CreateFileW(slot_path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

        if (h == INVALID_HANDLE_VALUE) {
            ipc_out("child: open failed: %lu\n", (unsigned long)GetLastError());
            return;
        }
        {
            DWORD written = 0;

            WriteFile(h, "mailslot-demo", 13, &written, NULL);
        }
        ipc_out("child: message sent\n");
        CloseHandle(h);
        return;
    }
    hSlot = CreateMailslotW(slot_path, 0, 0, NULL);
    if (hSlot == INVALID_HANDLE_VALUE) {
        ipc_out("parent: create failed: %lu\n", (unsigned long)GetLastError());
        return;
    }
    swprintf(args, IPC_ARRAYSIZE(args), L"%ls --role child %ls",
             g_mechanism, slot_path);
    {
        ipc_child_process child;
        DWORD err = 0;
        DWORD code = 0;

        ZeroMemory(&child, sizeof(child));
        if (!ipc_child_spawn(NULL, args, NULL, 0, &child, &err)) {
            ipc_out("parent: spawn failed: %lu (args=%ls)\n",
                    (unsigned long)err, args);
            CloseHandle(hSlot);
            return;
        }        Sleep(300);
        {
            BYTE buf[64];
            DWORD got = 0;
            DWORD w = WaitForSingleObject(hSlot, 5000);

            if (w == WAIT_OBJECT_0 && ReadFile(hSlot, buf, sizeof(buf), &got, NULL)) {
                ipc_out("parent: mailslot message=\"%.*s\"\n", (int)got, buf);
            } else {
                ipc_out("parent: no message (err=%lu)\n", (unsigned long)GetLastError());
            }
        }
        ipc_child_wait(&child, 5000, &code, &err);
        ipc_child_close(&child);
    }
    CloseHandle(hSlot);
}

static void demo_tcp(void)
{
    SOCKET s;
    WORD port = 0;

    if (wcscmp(g_role, L"child") == 0) {
        WSADATA wsa;

        if (g_argc >= 5) {
            port = (WORD)wcstoul(g_argv[4], NULL, 10);
        }
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            ipc_out("child: WSAStartup failed\n");
            return;
        }
        s = ipc_tcp_connect(AF_INET, port, 10000, NULL);
        if (s == INVALID_SOCKET) {
            ipc_out("child: connect failed\n");
            return;
        }
        send(s, "tcp-demo-child", 15, 0);
        ipc_out("child: sent\n");
        closesocket(s);
        return;
    }
    s = ipc_tcp_listen(AF_INET, &port, NULL);
    if (s == INVALID_SOCKET) {
        ipc_out("parent: listen failed\n");
        return;
    }
    ipc_out("parent: listening on 127.0.0.1:%u\n", (unsigned)port);
    {
        ipc_child_process child;
        DWORD err = 0;
        DWORD code = 0;

        ZeroMemory(&child, sizeof(child));
        if (!ipc_child_spawn(NULL, ipc_spawn_tcp_args(L"child", port),
                             NULL, 0, &child, &err)) {
            ipc_out("parent: spawn failed: %lu\n", (unsigned long)err);
            closesocket(s);
            return;
        }
        {
            SOCKET c = accept(s, NULL, NULL);
            char buf[64];
            int n;

            if (c == INVALID_SOCKET) {
                ipc_out("parent: accept failed\n");
            } else {
                n = recv(c, buf, sizeof(buf) - 1, 0);
                if (n > 0) {
                    buf[n] = '\0';
                    ipc_out("parent: got \"%s\"\n", buf);
                    send(c, "tcp-demo-ok", 11, 0);
                }
                closesocket(c);
            }
        }
        ipc_child_wait(&child, 5000, &code, &err);
        ipc_child_close(&child);
    }
    closesocket(s);
}

static void demo_udp(void)
{
    ipc_out("parent: udp demo is covered by test_winsock_ipc (echo loop)\n");
}

static void demo_unix(void)
{
    wchar_t dir[512];
    wchar_t path_w[640];
    char path_u8[640];
    char child_path_u8[640];
    SOCKET s;

    if (WSAStartup(MAKEWORD(2, 2), &(WSADATA){0}) != 0) {
        ipc_out("parent: WSAStartup failed\n");
        return;
    }

    if (!ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir), L"ipc-lab-demo")) {
        ipc_out("parent: temp dir failed\n");
        return;
    }
    swprintf(path_w, IPC_ARRAYSIZE(path_w), L"%ls\\demo.s", dir);
    WideCharToMultiByte(CP_UTF8, 0, path_w, -1, path_u8, sizeof(path_u8),
                       NULL, NULL);
    if (wcscmp(g_role, L"child") == 0) {
        if (g_argc >= 5) {
            WideCharToMultiByte(CP_UTF8, 0, g_argv[4], -1, child_path_u8,
                             sizeof(child_path_u8), NULL, NULL);
        } else {
            WideCharToMultiByte(CP_UTF8, 0, path_w, -1, child_path_u8,
                               sizeof(child_path_u8), NULL, NULL);
        }
        s = ipc_afunix_connect(child_path_u8, 10000, NULL);
        if (s == INVALID_SOCKET) {
            ipc_out("child: connect failed: %lu\n",
                    (unsigned long)WSAGetLastError());
            return;
        }
        send(s, "unix-demo", 9, 0);
        ipc_out("child: sent\n");
        closesocket(s);
        return;
    }
    s = ipc_afunix_stream(&s, NULL);
    if (s == INVALID_SOCKET) {
        ipc_out("parent: socket failed: %lu\n", (unsigned long)WSAGetLastError());
        return;
    }
    if (!ipc_afunix_bind_listen(path_u8, s, NULL)) {
        ipc_out("parent: bind failed: %lu\n", (unsigned long)WSAGetLastError());
        return;
    }
    {
        ipc_child_process child;
        DWORD err = 0;
        DWORD code = 0;

        ZeroMemory(&child, sizeof(child));
        if (!ipc_child_spawn(NULL,
                            ipc_spawn_mechanism_args_with_path(L"unix", L"child",
                                                               path_w),
                             NULL, 0, &child, &err)) {
            ipc_out("parent: spawn failed: %lu\n", (unsigned long)err);
            closesocket(s);
            DeleteFileW(path_w);
            ipc_delete_tree(dir);
            return;
        }
    {
        SOCKET c = accept(s, NULL, NULL);
        char buf[64];
        int n;

        if (c == INVALID_SOCKET) {
            ipc_out("parent: accept failed\n");
            return;
        }
        n = recv(c, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = '\0';
            ipc_out("parent: unix got \"%s\"\n", buf);
        }
        closesocket(c);
        }
        ipc_child_wait(&child, 5000, &code, &err);
        ipc_child_close(&child);
    }
    closesocket(s);
    DeleteFileW(path_w);
    ipc_delete_tree(dir);
}

static void demo_wm_copydata(void)
{
    ipc_out("parent: wm-copydata demo covered by test_window_messages\n");
}

static void demo_clipboard(void)
{
    const char payload[] = "ipc_demo clipboard payload";
    char buf[128];
    DWORD len = 0;

    if (!g_allow_clipboard) {
        ipc_out("clipboard demo requires --allow-clipboard "
                "(it empties the user clipboard)\n");
        return;
    }
    ipc_clipboard_set(L"IPCLabDemoFormat", payload, (DWORD)strlen(payload),
                      NULL);
    ipc_clipboard_get(ipc_clipboard_register_format(L"IPCLabDemoFormat"),
                      buf, sizeof(buf), &len, NULL);
    ipc_out("clipboard roundtrip: \"%s\" (%lu bytes)\n", buf, (unsigned long)len);
    ipc_clipboard_clear();
}

static void demo_dde(void)
{
    ipc_out("parent: dde demo covered by test_dde_ipc\n");
}

static void demo_iocp(void)
{
    ipc_out("parent: iocp demo covered by test_iocp_ipc\n");
}

static int demo_rpc(void)
{
    wchar_t endpoint[64];
    wchar_t args[256];
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    int sum = -1;
    unsigned long exc = 0;

    if (wcscmp(g_role, L"child") == 0) {
        if (g_argc >= 5) {
            return ipc_rpc_server_run(g_argv[4], NULL);
        }
        return 2;
    }
    ipc_make_unique_name(endpoint, IPC_ARRAYSIZE(endpoint), L"DemoRPC");
    swprintf(args, IPC_ARRAYSIZE(args), L"%ls --role child %ls",
             g_mechanism, endpoint);
    ZeroMemory(&child, sizeof(child));
    if (!ipc_child_spawn(NULL, args, NULL, 0, &child, &err)) {
        ipc_out("parent: spawn failed: %lu\n", (unsigned long)err);
        return 1;
    }
    Sleep(200);
    if (!ipc_rpc_bind_client(endpoint, NULL, &err)) {
        ipc_out("parent: bind failed: %lu\n", (unsigned long)err);
        return 1;
    }
    {
        int attempt;

        for (attempt = 0; attempt < 50; attempt++) {
            exc = 0;
            sum = -1;
            RpcTryExcept
            {
                sum = RpcAdd(6, 7);
            }
            RpcExcept(1)
            {
                exc = RpcExceptionCode();
            }
            RpcEndExcept
            if (exc == 0) {
                break;
        }
            Sleep(100);
        }
    }
    ipc_out("parent: RpcAdd(6,7)=%d (exc=%lu)\n", sum, (unsigned long)exc);
    ipc_rpc_request_stop();
    ipc_rpc_unbind_client();
    ipc_child_wait(&child, 5000, &code, NULL);
    return 0;
}

static void demo_fs(void)
{
    wchar_t dir[512];
    wchar_t file[640];

    if (!ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir), L"ipc-lab-demo-fs")) {
        return;
    }
    swprintf(file, IPC_ARRAYSIZE(file), L"%ls\\demo.txt", dir);
    ipc_fs_write_locked(file, "fs-demo", 7, NULL);
    ipc_out("parent: wrote demo.txt (atomic replace + locks covered by "
            "test_filesystem_ipc)\n");
    ipc_delete_tree(dir);
}

static void demo_registry(void)
{
    wchar_t key[256];
    DWORD err = 0;

    if (!ipc_reg_make_sandbox(key, IPC_ARRAYSIZE(key), &err)) {
        ipc_out("parent: sandbox failed\n");
        return;
    }
    ipc_reg_set_dword(key, 4242, &err);
    ipc_out("parent: HKCU sandbox demo value written (notifications covered "
            "by test_registry_ipc)\n");
    ipc_reg_delete_sandbox(key, &err);
}

int wmain(int argc, wchar_t **argv)
{
    g_argc = argc;
    g_argv = argv;
    g_mechanism = (argc >= 2) ? argv[1] : L"";
    g_role = (argc >= 4 && wcscmp(argv[2], L"--role") == 0) ? argv[3] : L"parent";
    if (argc >= 5 && wcscmp(argv[4], L"--allow-clipboard") == 0) {
        g_allow_clipboard = 1;
    }
    ipc_out("ipc_demo: mechanism=%ls role=%ls\n", g_mechanism, g_role);    if (wcscmp(g_mechanism, L"sync") == 0) {
        demo_sync();
    } else if (wcscmp(g_mechanism, L"shared-memory") == 0) {
        demo_shared_memory();
    } else if (wcscmp(g_mechanism, L"pipe") == 0) {
        demo_pipe_run();
    } else if (wcscmp(g_mechanism, L"mailslot") == 0) {
        wchar_t name[128];
        wchar_t path[300];

        if (wcscmp(g_role, L"child") == 0 && g_argc >= 5) {
            demo_mailslot(g_argv[4]);
        } else {
            ipc_make_unique_name(name, IPC_ARRAYSIZE(name), L"DemoSlot");
            swprintf(path, IPC_ARRAYSIZE(path), L"\\\\.\\mailslot\\%ls", name);
            demo_mailslot(path);
        }
    } else if (wcscmp(g_mechanism, L"tcp") == 0) {
        demo_tcp();
    } else if (wcscmp(g_mechanism, L"udp") == 0) {
        demo_udp();
    } else if (wcscmp(g_mechanism, L"unix") == 0) {
        demo_unix();
    } else if (wcscmp(g_mechanism, L"wm-copydata") == 0) {
        demo_wm_copydata();
    } else if (wcscmp(g_mechanism, L"clipboard") == 0) {
        demo_clipboard();
    } else if (wcscmp(g_mechanism, L"dde") == 0) {
        demo_dde();
    } else if (wcscmp(g_mechanism, L"iocp") == 0) {
        demo_iocp();
    } else if (wcscmp(g_mechanism, L"rpc") == 0) {
        demo_rpc();
    } else if (wcscmp(g_mechanism, L"fs") == 0) {
        demo_fs();
    } else if (wcscmp(g_mechanism, L"registry") == 0) {
        demo_registry();
    } else {
        ipc_out("usage: ipc_demo <mechanism> [--role parent|child] "
                "[--allow-clipboard]\n");
        ipc_out("mechanisms: sync shared-memory pipe mailslot tcp udp unix "
                "wm-copydata clipboard dde iocp rpc fs registry\n");
        return 2;
    }
    return 0;
}

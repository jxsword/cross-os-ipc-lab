#include "ipc_lab/window_messages.h"

#include "ipc_lab/error.h"

static const wchar_t *g_wm_last_class = NULL;
static HWND g_wm_hwnd = NULL;

static LRESULT WINAPI ipc_wm_wndproc(HWND hwnd, UINT msg, WPARAM wParam,
                                     LPARAM lParam)
{
    if (msg == WM_COPYDATA) {
        PCOPYDATASTRUCT cds = (PCOPYDATASTRUCT)lParam;

        if (cds != NULL && cds->lpData != NULL && cds->cbData > 0) {
            /* The receiver must copy the data: the sender owns lParam memory
             * and must not modify or free it (documented WM_COPYDATA rule). */
            DWORD len = cds->cbData;
            void *copy = NULL;

            if (len <= 64 * 1024) {
                copy = HeapAlloc(GetProcessHeap(), 0, len);
            }
            if (copy == NULL) {
                return 0;
            }
            memcpy(copy, cds->lpData, len);
            ipc_out("wm_copydata: received %lu bytes, copied into receiver memory\n",
                    (unsigned long)len);
            /* WM_COPYDATA's cross-process reply only carries TRUE/FALSE, so
             * confirm the exact length by posting back to the sender. */
            if (cds->dwData != 0) {
                PostMessageW((HWND)(ULONG_PTR)cds->dwData, IPC_WM_CONFIRM, len,
                            0);
            }
            return TRUE;
        }
        return FALSE;
    }
    if (msg == IPC_WM_QUIT_CHILD) {
        PostMessageW(hwnd, WM_QUIT, 0, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND ipc_wm_create_receiver_window(const wchar_t *class_name, DWORD *err_out)
{
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    HWND hwnd;

    if (class_name == NULL || class_name[0] == L'\0') {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return NULL;
    }
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ipc_wm_wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = class_name;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return NULL;
    }
    hwnd = CreateWindowExW(0, class_name, L"IPCLabWMReceiver", 0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, inst, NULL);
    if (hwnd == NULL) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return NULL;
    }
    g_wm_last_class = class_name;
    g_wm_hwnd = hwnd;
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return hwnd;
}

static DWORD g_confirm_len = 0;

static LRESULT WINAPI ipc_wm_confirm_wndproc(HWND hwnd, UINT msg, WPARAM wParam,
                                             LPARAM lParam)
{
    if (msg == IPC_WM_CONFIRM) {
        g_confirm_len = (DWORD)wParam;
        return 0;
    }
    if (msg == IPC_WM_QUIT_CHILD) {
        PostMessageW(hwnd, WM_QUIT, 0, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND ipc_wm_create_confirm_window(const wchar_t *class_name, DWORD *err_out)
{
    HINSTANCE inst = GetModuleHandleW(NULL);
    WNDCLASSEXW wc;
    HWND hwnd;

    if (class_name == NULL || class_name[0] == L'\0') {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return NULL;
    }
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ipc_wm_confirm_wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = class_name;
    if (RegisterClassExW(&wc) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return NULL;
    }
    hwnd = CreateWindowExW(0, class_name, L"IPCLabWMConfirm", 0, 0, 0, 0, 0,
                           HWND_MESSAGE, NULL, inst, NULL);
    if (hwnd == NULL) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return NULL;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return hwnd;
}

BOOL ipc_wm_pump_confirm(HWND hwnd, DWORD timeout_ms, DWORD *len_out,
                         DWORD *err_out)
{
    ULONGLONG deadline = GetTickCount64() + timeout_ms;
    MSG msg;

    while (GetTickCount64() < deadline) {
        DWORD w = MsgWaitForMultipleObjectsEx(0, NULL, 50, QS_ALLINPUT,
                                              MWMO_INPUTAVAILABLE);

        if (w == WAIT_OBJECT_0) {
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    break;
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (g_confirm_len != 0) {
                if (len_out != NULL) {
                    *len_out = g_confirm_len;
                }
                if (err_out != NULL) {
                    *err_out = ERROR_SUCCESS;
                }
                return TRUE;
            }
        }
    }
    if (err_out != NULL) {
        *err_out = ERROR_TIMEOUT;
    }
    return FALSE;
}

BOOL ipc_wm_pump(HWND hwnd, DWORD timeout_ms, DWORD *err_out)
{
    ULONGLONG deadline = GetTickCount64() + timeout_ms;
    MSG msg;

    while (GetTickCount64() < deadline) {
        DWORD w = MsgWaitForMultipleObjectsEx(0, NULL, 100, QS_ALLINPUT,
                                              MWMO_INPUTAVAILABLE);

        if (w == WAIT_OBJECT_0) {
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    if (err_out != NULL) {
                        *err_out = ERROR_SUCCESS;
                    }
                    return TRUE;
                }
                if (!IsWindow(hwnd) && msg.hwnd != hwnd) {
                    /* keep pumping foreign messages */
                }
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    if (err_out != NULL) {
        *err_out = ERROR_TIMEOUT;
    }
    return FALSE;
}

HWND ipc_wm_find_window(const wchar_t *class_name, DWORD *err_out)
{
    HWND hwnd = FindWindowW(class_name, NULL);

    if (hwnd == NULL) {
        if (err_out != NULL) {
            *err_out = GetLastError();
        }
        return NULL;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return hwnd;
}

LRESULT ipc_wm_send_copydata(HWND target, HWND sender_hwnd, const void *data,
                             DWORD len, DWORD timeout_ms, DWORD *err_out)
{
    COPYDATASTRUCT cds;
    LRESULT reply;

    if (target == NULL || data == NULL || len == 0) {
        if (err_out != NULL) {
            *err_out = ERROR_INVALID_PARAMETER;
        }
        return 0;
    }
    ZeroMemory(&cds, sizeof(cds));
    cds.dwData = (ULONG_PTR)sender_hwnd;
    cds.cbData = len;
    cds.lpData = (void *)data;
    reply = SendMessageTimeoutW(target, WM_COPYDATA, (WPARAM)g_wm_hwnd,
                               (LPARAM)&cds, SMTO_NORMAL | SMTO_ABORTIFHUNG,
                               timeout_ms, NULL);
    if (reply == 0) {
        DWORD code = GetLastError();

        if (err_out != NULL) {
            *err_out = (code == ERROR_SUCCESS) ? ERROR_TIMEOUT : code;
        }
        return 0;
    }
    if (err_out != NULL) {
        *err_out = ERROR_SUCCESS;
    }
    return reply;
}

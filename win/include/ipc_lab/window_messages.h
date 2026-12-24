#ifndef IPC_LAB_WINDOW_MESSAGES_H
#define IPC_LAB_WINDOW_MESSAGES_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M08 window messages: message-only windows, SendMessageTimeout,
 * WM_COPYDATA and window discovery across two processes. */

#define IPC_WM_QUIT_CHILD (WM_APP + 1)
#define IPC_WM_TEST_DONE (WM_APP + 2)
#define IPC_WM_CONFIRM (WM_APP + 3)

/* Registers a message-only window class and creates the window. The window
 * procedure handles WM_COPYDATA (copies the payload into a buffer it owns,
 * then POSTS IPC_WM_CONFIRM with the length to the sender's window passed in
 * COPYDATASTRUCT.dwData) and replies TRUE. */
HWND ipc_wm_create_receiver_window(const wchar_t *class_name, DWORD *err_out);

/* Creates a window that records the last IPC_WM_CONFIRM length it receives. */
HWND ipc_wm_create_confirm_window(const wchar_t *class_name, DWORD *err_out);
BOOL ipc_wm_pump_confirm(HWND hwnd, DWORD timeout_ms, DWORD *len_out,
                         DWORD *err_out);

/* Pumps messages until IPC_WM_QUIT_CHILD or timeout; returns FALSE on error. */
BOOL ipc_wm_pump(HWND hwnd, DWORD timeout_ms, DWORD *err_out);

/* Finds a message-only window by class name (window discovery). */
HWND ipc_wm_find_window(const wchar_t *class_name, DWORD *err_out);

/* Sends WM_COPYDATA synchronously with a timeout; returns TRUE on success
 * (the documented cross-process reply is only TRUE/FALSE). The exact
 * payload length comes back via IPC_WM_CONFIRM posted to sender_hwnd. */
LRESULT ipc_wm_send_copydata(HWND target, HWND sender_hwnd, const void *data,
                             DWORD len, DWORD timeout_ms, DWORD *err_out);

#endif /* IPC_LAB_WINDOW_MESSAGES_H */

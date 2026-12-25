#ifndef IPC_LAB_FILESYSTEM_IPC_H
#define IPC_LAB_FILESYSTEM_IPC_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* M12 file-system exchange: locking, atomic replace, change notifications. */
BOOL ipc_fs_write_locked(const wchar_t *path, const void *data, DWORD len,
                         DWORD *err_out);
BOOL ipc_fs_read_exact(const wchar_t *path, void *buf, DWORD len,
                       DWORD timeout_ms, DWORD *err_out);

/* Atomically replaces dest with source content (MoveFileExW REPLACE_EXISTING). */
BOOL ipc_fs_atomic_replace(const wchar_t *src, const wchar_t *dest,
                          DWORD *err_out);

/* Writer side: exclusive write lock with timeout; returns handle via out. */
BOOL ipc_fs_lock_writer(const wchar_t *path, HANDLE *out, DWORD *err_out);
BOOL ipc_fs_unlock(HANDLE h, DWORD *err_out);

/* Overlapped ReadDirectoryChangesW on dir; returns FALSE on timeout. */
BOOL ipc_fs_watch_dir(const wchar_t *dir, DWORD timeout_ms,
                      wchar_t *changed_name, size_t name_cap,
                      DWORD *err_out);

/* FindFirstChangeNotificationW (coarse-grained alternative). */
BOOL ipc_fs_wait_change(const wchar_t *dir, DWORD timeout_ms, DWORD *err_out);

#endif /* IPC_LAB_FILESYSTEM_IPC_H */

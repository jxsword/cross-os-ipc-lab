#ifndef IPC_LAB_COMMON_H
#define IPC_LAB_COMMON_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define IPC_ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define IPC_UNUSED(x) ((void)(x))

/* Console/file output. UTF-8 byte output when redirected; WriteConsoleW when attached to a console. */
void ipc_out(const char *fmt, ...);
void ipc_outv(const char *fmt, va_list ap);

/* UTF-16 <-> UTF-8 helpers (always NUL terminated when capacity > 0). */
void ipc_utf16_to_utf8(const wchar_t *src, char *dst, size_t dst_cap);
void ipc_utf8_to_utf16(const char *src, wchar_t *dst, size_t dst_cap);

/* GUID / unique names. */
void ipc_guid_to_string_w(const GUID *g, wchar_t *buf, size_t cap);
void ipc_make_unique_name(wchar_t *buf, size_t cap, const wchar_t *prefix);
DWORD ipc_new_guid(GUID *g);

/* Environment helpers. */
BOOL ipc_env_flag(const wchar_t *name);

/* OS version via ntdll!RtlGetVersion (real build number, manifest independent). */
DWORD ipc_get_os_version(DWORD *major, DWORD *minor, DWORD *build);

#endif /* IPC_LAB_COMMON_H */

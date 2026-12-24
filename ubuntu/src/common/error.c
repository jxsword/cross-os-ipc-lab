#include "ipc_lab/error.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *ipc_format_errno(int err)
{
    static _Thread_local char buf[256];
    if (err == 0) {
        return "no error (0)";
    }
    char *msg = strerror_r(err, buf, sizeof(buf));
    if (msg == NULL) {
        snprintf(buf, sizeof(buf), "unknown errno %d", err);
        return buf;
    }
    static _Thread_local char out[2][320];
    static _Thread_local int slot = 0;
    slot ^= 1;
    snprintf(out[slot], sizeof(out[slot]), "%d (%s)", err, msg);
    return out[slot];
}

const char *ipc_last_error_string(void)
{
    return ipc_format_errno(errno);
}

void ipc_log(const char *role, const char *fmt, ...)
{
    va_list ap;
    fprintf(stderr, "[%s] ", role != NULL ? role : "IPC");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

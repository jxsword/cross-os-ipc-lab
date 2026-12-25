#include "ipc_lab/common.h"
#include "ipc_lab/error.h"

#include <pthread.h>

#define IPC_ERR_SLOTS 8
#define IPC_ERR_CAP 512

static char g_ipc_err_bufs[IPC_ERR_SLOTS][IPC_ERR_CAP];
static _Atomic long g_ipc_err_slot = -1;
static pthread_mutex_t g_ipc_err_lock = PTHREAD_MUTEX_INITIALIZER;

const char *ipc_format_errno(int err)
{
    long slot = atomic_fetch_add(&g_ipc_err_slot, 1) + 1;
    char *buf = g_ipc_err_bufs[(size_t)slot % IPC_ERR_SLOTS];

    pthread_mutex_lock(&g_ipc_err_lock);
    snprintf(buf, IPC_ERR_CAP, "errno %d: %s", err, strerror(err));
    pthread_mutex_unlock(&g_ipc_err_lock);
    return buf;
}

const char *ipc_format_last_errno(void)
{
    return ipc_format_errno(errno);
}

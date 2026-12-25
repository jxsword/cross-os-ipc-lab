#include "ipc_lab/common.h"

#include <pthread.h>

static pthread_mutex_t g_ipc_out_lock = PTHREAD_MUTEX_INITIALIZER;
static _Atomic long g_ipc_name_seq = -1;

void ipc_outv(const char *fmt, va_list ap)
{
    char buf[2048];
    int n = vsnprintf(buf, sizeof(buf), (fmt != NULL) ? fmt : "", ap);
    size_t len;

    if (n < 0) {
        return;
    }
    len = ((size_t)n < sizeof(buf)) ? (size_t)n : sizeof(buf) - 1;
    pthread_mutex_lock(&g_ipc_out_lock);
    fwrite(buf, 1, len, stdout);
    fflush(stdout);
    pthread_mutex_unlock(&g_ipc_out_lock);
}

void ipc_out(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    ipc_outv(fmt, ap);
    va_end(ap);
}

void ipc_make_unique_name(char *buf, size_t cap, const char *prefix)
{
    long seq;
    struct timespec ts;
    uint64_t ns;

    if (buf == NULL || cap == 0) {
        return;
    }
    seq = atomic_fetch_add(&g_ipc_name_seq, 1) + 1;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ns = (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
    snprintf(buf, cap, "%s_%d_%llu_%ld",
             (prefix != NULL) ? prefix : "IPCLab",
             (int)getpid(),
             (unsigned long long)ns,
             seq);
    buf[cap - 1] = '\0';
}

bool ipc_env_flag(const char *name)
{
    const char *v;

    if (name == NULL || name[0] == '\0') {
        return false;
    }
    v = getenv(name);
    if (v == NULL || v[0] == '\0') {
        return false;
    }
    return (strcasecmp(v, "1") == 0 || strcasecmp(v, "true") == 0 || strcasecmp(v, "yes") == 0);
}

uint64_t ipc_now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)ts.tv_nsec / 1000000ull;
}

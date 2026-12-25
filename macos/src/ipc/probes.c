#include "ipc_lab/probes.h"
#include "ipc_lab/posix_shm.h"

#include <mach/mach.h>
#include <mach/error.h>
#include <sys/socket.h>
#include <sys/un.h>

void ipc_probe_no_posix_mq(ipc_probe_result *out)
{
    out->name = "posix_mq";
#if __has_include(<mqueue.h>)
    out->available = true;
    out->err = 0;
    snprintf(out->detail, sizeof(out->detail), "unexpected: <mqueue.h> present");
#else
    out->available = false;
    out->err = ENOSYS;
    snprintf(out->detail, sizeof(out->detail),
             "no <mqueue.h>; mq_open unavailable (macOS)");
#endif
}

void ipc_probe_sem_init_enosys(ipc_probe_result *out)
{
    int e = 0;
    int rc = ipc_posix_sem_init_probe(&e);

    out->name = "sem_init";
    out->available = (rc == 0);
    out->err = (rc == 0) ? 0 : e;
    snprintf(out->detail, sizeof(out->detail),
             "sem_init rc=%d errno=%d (expect ENOSYS=%d)", rc, e, ENOSYS);
}

void ipc_probe_local_peercred(ipc_probe_result *out)
{
    out->name = "local_peercred";
#if defined(LOCAL_PEERCRED) && defined(LOCAL_PEERPID)
    out->available = true;
    out->err = 0;
    snprintf(out->detail, sizeof(out->detail),
             "LOCAL_PEERCRED=%d LOCAL_PEERPID=%d struct xucred ok",
             (int)LOCAL_PEERCRED, (int)LOCAL_PEERPID);
#else
    out->available = false;
    out->err = ENOSYS;
    snprintf(out->detail, sizeof(out->detail), "LOCAL_PEERCRED/LOCAL_PEERPID missing");
#endif
}

void ipc_probe_no_so_peercred(ipc_probe_result *out)
{
    out->name = "so_peercred";
#ifdef SO_PEERCRED
    out->available = true;
    out->err = 0;
    snprintf(out->detail, sizeof(out->detail), "unexpected: SO_PEERCRED defined");
#else
    out->available = false;
    out->err = ENOSYS;
    snprintf(out->detail, sizeof(out->detail), "SO_PEERCRED undefined (macOS)");
#endif
}

void ipc_probe_no_abstract_unix(ipc_probe_result *out)
{
    struct sockaddr_un addr;
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);

    out->name = "abstract_unix";
    if (fd < 0) {
        out->available = false;
        out->err = errno;
        snprintf(out->detail, sizeof(out->detail), "socket failed: errno=%d", errno);
        return;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    /* 抽象命名空间写法：sun_path[0] = 0，地址长度 1 */
    if (bind(fd, (const struct sockaddr *)&addr,
             (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1)) == 0) {
        out->available = true;
        out->err = 0;
        snprintf(out->detail, sizeof(out->detail), "abstract bind unexpectedly succeeded");
    } else {
        out->available = false;
        out->err = errno;
        snprintf(out->detail, sizeof(out->detail),
                 "abstract bind failed as expected (errno=%d)", errno);
    }
    close(fd);
}

void ipc_probe_mach_send_error_codes(ipc_probe_result *out)
{
    char tmp[96];

    out->name = "mach_send_errors";
    out->available = true;
    out->err = 0;
#ifdef MACH_SEND_Q_FULL
    snprintf(out->detail, sizeof(out->detail), "Q_FULL=0x%x", (unsigned)MACH_SEND_Q_FULL);
#else
    snprintf(out->detail, sizeof(out->detail), "Q_FULL=undefined");
#endif
#ifdef MACH_SEND_WOULD_BLOCK
    snprintf(tmp, sizeof(tmp), "; WOULD_BLOCK=0x%x", (unsigned)MACH_SEND_WOULD_BLOCK);
#else
    snprintf(tmp, sizeof(tmp), "; WOULD_BLOCK=undefined");
#endif
    strncat(out->detail, tmp, sizeof(out->detail) - strlen(out->detail) - 1);
}

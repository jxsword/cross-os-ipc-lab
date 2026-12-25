#include "ipc_lab/kqueue_ipc.h"

static void ipc_kq_ev_set(struct kevent64_s *ev, uint64_t ident, int16_t filter,
                          uint16_t flags, uint32_t fflags, int64_t data, uint64_t udata)
{
    memset(ev, 0, sizeof(*ev));
    ev->ident = ident;
    ev->filter = filter;
    ev->flags = flags;
    ev->fflags = fflags;
    ev->data = data;
    ev->udata = udata;
}

int ipc_kq_create(void)
{
    return kqueue();
}

int ipc_kq_add_fd(int kq, int fd)
{
    struct kevent64_s ev;

    if (kq < 0 || fd < 0) {
        errno = EINVAL;
        return -1;
    }
    ipc_kq_ev_set(&ev, (uint64_t)fd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, 0);
    return kevent64(kq, &ev, 1, NULL, 0, 0, NULL);
}

int ipc_kq_add_machport(int kq, mach_port_t recv)
{
    struct kevent64_s ev;

    if (kq < 0 || recv == MACH_PORT_NULL) {
        errno = EINVAL;
        return -1;
    }
    ipc_kq_ev_set(&ev, (uint64_t)recv, EVFILT_MACHPORT, EV_ADD | EV_ENABLE, 0, 0, 0);
    return kevent64(kq, &ev, 1, NULL, 0, 0, NULL);
}

int ipc_kq_add_proc_exit(int kq, pid_t pid)
{
    struct kevent64_s ev;

    if (kq < 0 || pid <= 0) {
        errno = EINVAL;
        return -1;
    }
    ipc_kq_ev_set(&ev, (uint64_t)pid, EVFILT_PROC, EV_ADD | EV_ENABLE, NOTE_EXIT, 0, 0);
    return kevent64(kq, &ev, 1, NULL, 0, 0, NULL);
}

int ipc_kq_add_user(int kq, uint64_t ident)
{
    struct kevent64_s ev;

    if (kq < 0) {
        errno = EINVAL;
        return -1;
    }
    ipc_kq_ev_set(&ev, ident, EVFILT_USER, EV_ADD | EV_ENABLE | EV_CLEAR, 0, 0, 0);
    return kevent64(kq, &ev, 1, NULL, 0, 0, NULL);
}

int ipc_kq_trigger_user(int kq, uint64_t ident)
{
    struct kevent64_s ev;

    if (kq < 0) {
        errno = EINVAL;
        return -1;
    }
    ipc_kq_ev_set(&ev, ident, EVFILT_USER, 0, NOTE_TRIGGER, 0, 0);
    return kevent64(kq, &ev, 1, NULL, 0, 0, NULL);
}

int ipc_kq_wait_event(int kq, struct kevent64_s *out, unsigned timeout_ms)
{
    struct timespec ts;
    struct timespec *pts = NULL;
    int n;

    if (kq < 0 || out == NULL) {
        errno = EINVAL;
        return -1;
    }
    if (timeout_ms > 0) {
        ts.tv_sec = (time_t)(timeout_ms / 1000);
        ts.tv_nsec = (long)(timeout_ms % 1000) * 1000000L;
        pts = &ts;
    }
    n = kevent64(kq, NULL, 0, out, 1, 0, pts);
    if (n < 0) {
        return -1;
    }
    return n; /* 1 = 有事件，0 = 超时 */
}

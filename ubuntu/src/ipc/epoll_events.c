#include "ipc_lab/epoll_events.h"

#include <errno.h>
#include <sys/epoll.h>

int ipc_epoll_create(int flags)
{
    return epoll_create1(flags | EPOLL_CLOEXEC);
}

int ipc_epoll_add(int ep, int fd, uint32_t events, uint64_t data)
{
    struct epoll_event ev;
    ev.events = events;
    ev.data.u64 = data;
    return epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev);
}

int ipc_epoll_mod(int ep, int fd, uint32_t events, uint64_t data)
{
    struct epoll_event ev;
    ev.events = events;
    ev.data.u64 = data;
    return epoll_ctl(ep, EPOLL_CTL_MOD, fd, &ev);
}

int ipc_epoll_wait(int ep, struct epoll_event *out, int maxevents, int timeout_ms)
{
    int r;
    do {
        r = epoll_wait(ep, out, maxevents, timeout_ms);
    } while (r < 0 && errno == EINTR);
    return r;
}

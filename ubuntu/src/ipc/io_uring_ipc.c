#include "ipc_lab/io_uring_ipc.h"

#include <errno.h>
#include <poll.h>
#include <stdatomic.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef IORING_ENTER_GETEVENTS
#define IORING_ENTER_GETEVENTS (1U << 0)
#endif

static size_t ipc_page_align(size_t n)
{
    long ps = sysconf(_SC_PAGESIZE);
    if (ps <= 0) ps = 4096;
    return ((n + (size_t)ps - 1) / (size_t)ps) * (size_t)ps;
}

int ipc_uring_setup_ring(ipc_uring_ring *r, unsigned int entries)
{
    if (r == NULL || entries == 0) {
        errno = EINVAL;
        return -1;
    }
    memset(r, 0, sizeof(*r));
    r->fd = -1;

    int fd = (int)syscall(SYS_io_uring_setup, entries, &r->params);
    if (fd < 0) {
        return -1;
    }
    r->fd = fd;

    size_t sq_size = ipc_page_align(r->params.sq_off.array +
                                    r->params.sq_entries * sizeof(uint32_t));
    size_t cq_size = ipc_page_align(r->params.cq_off.cqes +
                                    r->params.cq_entries * sizeof(struct io_uring_cqe));
    int prot = PROT_READ | PROT_WRITE;
    int flags = MAP_SHARED | MAP_POPULATE;

    if (r->params.features & IORING_FEAT_SINGLE_MMAP) {
        size_t sz = sq_size > cq_size ? sq_size : cq_size;
        r->sq_ring = mmap(NULL, sz, prot, flags, fd, IORING_OFF_SQ_RING);
        if (r->sq_ring == MAP_FAILED) {
            r->sq_ring = NULL;
            goto fail;
        }
        r->cq_ring = r->sq_ring;
    } else {
        r->sq_ring = mmap(NULL, sq_size, prot, flags, fd, IORING_OFF_SQ_RING);
        if (r->sq_ring == MAP_FAILED) {
            r->sq_ring = NULL;
            goto fail;
        }
        r->cq_ring = mmap(NULL, cq_size, prot, flags, fd, IORING_OFF_CQ_RING);
        if (r->cq_ring == MAP_FAILED) {
            r->cq_ring = NULL;
            goto fail;
        }
    }

    size_t sqes_size = ipc_page_align(r->params.sq_entries * sizeof(struct io_uring_sqe));
    r->sqes = mmap(NULL, sqes_size, prot, flags, fd, IORING_OFF_SQES);
    if (r->sqes == MAP_FAILED) {
        r->sqes = NULL;
        goto fail;
    }

    r->sq_head = (uint32_t *)(r->sq_ring + r->params.sq_off.head);
    r->sq_tail = (uint32_t *)(r->sq_ring + r->params.sq_off.tail);
    r->sq_array = (uint32_t *)(r->sq_ring + r->params.sq_off.array);
    r->sq_mask = *(uint32_t *)(r->sq_ring + r->params.sq_off.ring_mask);
    r->cq_head = (uint32_t *)(r->cq_ring + r->params.cq_off.head);
    r->cq_tail = (uint32_t *)(r->cq_ring + r->params.cq_off.tail);
    r->cq_flags = (uint32_t *)(r->cq_ring + r->params.cq_off.flags);
    r->cq_mask = *(uint32_t *)(r->cq_ring + r->params.cq_off.ring_mask);
    return 0;

fail:
    {
        int saved = errno;
        ipc_uring_close_ring(r);
        errno = saved;
        return -1;
    }
}

void ipc_uring_close_ring(ipc_uring_ring *r)
{
    if (r == NULL) {
        return;
    }
    if (r->sqes != NULL) munmap(r->sqes, ipc_page_align(r->params.sq_entries * sizeof(struct io_uring_sqe)));
    if (r->cq_ring != NULL && r->cq_ring != r->sq_ring) {
        munmap(r->cq_ring, ipc_page_align(r->params.cq_off.cqes +
                                          r->params.cq_entries * sizeof(struct io_uring_cqe)));
    }
    if (r->sq_ring != NULL) {
        munmap(r->sq_ring, ipc_page_align(r->params.sq_off.array +
                                          r->params.sq_entries * sizeof(uint32_t)));
    }
    if (r->fd >= 0) close(r->fd);
    memset(r, 0, sizeof(*r));
    r->fd = -1;
}

static int ipc_uring_push_sqe(ipc_uring_ring *r, struct io_uring_sqe *sqe)
{
    uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)r->sq_tail,
                                         memory_order_relaxed);
    uint32_t idx = tail & r->sq_mask;
    /* Copy into shared SQ ring; caller initializes sqe fields. */
    memcpy(&r->sqes[idx], sqe, sizeof(*sqe));
    r->sq_array[idx] = idx;
    atomic_store_explicit((_Atomic uint32_t *)r->sq_tail, tail + 1,
                          memory_order_release);
    return (int)syscall(SYS_io_uring_enter, r->fd, 1, 0, 0, NULL, 0);
}

int ipc_uring_submit_nop(ipc_uring_ring *r, uint64_t user_data)
{
    struct io_uring_sqe sqe;
    memset(&sqe, 0, sizeof(sqe));
    sqe.opcode = IORING_OP_NOP;
    sqe.user_data = user_data;
    return ipc_uring_push_sqe(r, &sqe);
}

int ipc_uring_submit_readv(ipc_uring_ring *r, int fd, struct iovec *iov,
                           unsigned int iovcnt, off_t offset, uint64_t user_data)
{
    struct io_uring_sqe sqe;
    memset(&sqe, 0, sizeof(sqe));
    sqe.opcode = IORING_OP_READV;
    sqe.fd = fd;
    sqe.off = offset;
    sqe.addr = (uint64_t)(uintptr_t)iov;
    sqe.len = iovcnt;
    sqe.user_data = user_data;
    return ipc_uring_push_sqe(r, &sqe);
}

int ipc_uring_submit_writev(ipc_uring_ring *r, int fd, struct iovec *iov,
                            unsigned int iovcnt, off_t offset, uint64_t user_data)
{
    struct io_uring_sqe sqe;
    memset(&sqe, 0, sizeof(sqe));
    sqe.opcode = IORING_OP_WRITEV;
    sqe.fd = fd;
    sqe.off = offset;
    sqe.addr = (uint64_t)(uintptr_t)iov;
    sqe.len = iovcnt;
    sqe.user_data = user_data;
    return ipc_uring_push_sqe(r, &sqe);
}

int ipc_uring_wait_cqe(ipc_uring_ring *r, struct io_uring_cqe **out_cqe,
                       int timeout_ms)
{
    if (r == NULL || out_cqe == NULL) {
        errno = EINVAL;
        return -1;
    }
    struct pollfd pfd = { .fd = r->fd, .events = POLLIN };
    int pr = poll(&pfd, 1, timeout_ms);
    if (pr <= 0) {
        errno = pr == 0 ? ETIMEDOUT : errno;
        return -1;
    }
    long got = syscall(SYS_io_uring_enter, r->fd, 0, 1, IORING_ENTER_GETEVENTS,
                       NULL, 0);
    if (got < 0) {
        return -1;
    }
    uint32_t head = atomic_load_explicit((_Atomic uint32_t *)r->cq_head,
                                         memory_order_relaxed);
    uint32_t tail = atomic_load_explicit((_Atomic uint32_t *)r->cq_tail,
                                         memory_order_acquire);
    if (head == tail) {
        errno = EAGAIN;
        return -1;
    }
    struct io_uring_cqe *cqe = (struct io_uring_cqe *)
        (r->cq_ring + r->params.cq_off.cqes +
         (size_t)(head & r->cq_mask) * sizeof(struct io_uring_cqe));
    *out_cqe = cqe;
    return 0;
}

void ipc_uring_advance_cq(ipc_uring_ring *r)
{
    uint32_t head = atomic_load_explicit((_Atomic uint32_t *)r->cq_head,
                                         memory_order_relaxed);
    atomic_store_explicit((_Atomic uint32_t *)r->cq_head, head + 1,
                          memory_order_release);
}

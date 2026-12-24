#ifndef IPC_LAB_IO_URING_IPC_H
#define IPC_LAB_IO_URING_IPC_H

#include <linux/io_uring.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/uio.h>

typedef struct {
    int fd;
    struct io_uring_params params;
    unsigned char *sq_ring;
    unsigned char *cq_ring;
    struct io_uring_sqe *sqes;
    uint32_t sq_mask;
    uint32_t cq_mask;
    uint32_t *sq_head;
    uint32_t *sq_tail;
    uint32_t *cq_head;
    uint32_t *cq_tail;
    uint32_t *sq_array;
    uint32_t *cq_flags;
} ipc_uring_ring;

int ipc_uring_setup_ring(ipc_uring_ring *r, unsigned int entries);
void ipc_uring_close_ring(ipc_uring_ring *r);
int ipc_uring_submit_nop(ipc_uring_ring *r, uint64_t user_data);
int ipc_uring_submit_readv(ipc_uring_ring *r, int fd, struct iovec *iov,
                           unsigned int iovcnt, off_t offset, uint64_t user_data);
int ipc_uring_submit_writev(ipc_uring_ring *r, int fd, struct iovec *iov,
                            unsigned int iovcnt, off_t offset, uint64_t user_data);
int ipc_uring_wait_cqe(ipc_uring_ring *r, struct io_uring_cqe **out_cqe,
                       int timeout_ms);
void ipc_uring_advance_cq(ipc_uring_ring *r);

#endif

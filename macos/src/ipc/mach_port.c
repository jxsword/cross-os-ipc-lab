#include "ipc_lab/mach_port.h"
#include "ipc_lab/error.h"

#include <string.h>

#define IPC_MACH_RCV_TIMEOUT_MS 30000

static kern_return_t ipc_mach_msg_send_raw(mach_msg_header_t *h, mach_msg_size_t size,
                                           unsigned timeout_ms)
{
    unsigned int opt = (unsigned int)MACH_SEND_MSG;

    if (timeout_ms > 0) {
        opt |= (unsigned int)MACH_SEND_TIMEOUT;
    }
    return mach_msg(h, opt, size, 0, MACH_PORT_NULL,
                    (timeout_ms > 0) ? (mach_msg_timeout_t)timeout_ms : MACH_MSG_TIMEOUT_NONE,
                    MACH_PORT_NULL);
}

static kern_return_t ipc_mach_msg_recv_raw(mach_msg_header_t *h, mach_msg_size_t rcv_size,
                                           mach_port_t recv, unsigned timeout_ms)
{
    unsigned int opt = (unsigned int)MACH_RCV_MSG;

    if (timeout_ms > 0) {
        opt |= (unsigned int)MACH_RCV_TIMEOUT;
    }
    return mach_msg(h, opt, 0, rcv_size, recv,
                    (timeout_ms > 0) ? (mach_msg_timeout_t)timeout_ms : MACH_MSG_TIMEOUT_NONE,
                    MACH_PORT_NULL);
}

int ipc_mach_port_create_pair(mach_port_t *recv, mach_port_t *send)
{
    kern_return_t kr;

    if (recv == NULL || send == NULL) {
        errno = EINVAL;
        return -1;
    }
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, recv);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    kr = mach_port_insert_right(mach_task_self(), *recv, *recv, MACH_MSG_TYPE_MAKE_SEND);
    if (kr != KERN_SUCCESS) {
        int e = (int)kr;
        (void)mach_port_deallocate(mach_task_self(), *recv);
        errno = e;
        return -1;
    }
    *send = *recv;
    return 0;
}

int ipc_mach_port_set_qlimit(mach_port_t recv, mach_port_msgcount_t qlimit)
{
    mach_port_limits_t limits;
    kern_return_t kr;

    if (recv == MACH_PORT_NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&limits, 0, sizeof(limits));
    limits.mpl_qlimit = qlimit;
    kr = mach_port_set_attributes(mach_task_self(), recv, MACH_PORT_LIMITS_INFO,
                                  (mach_port_info_t)&limits, MACH_PORT_LIMITS_INFO_COUNT);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    return 0;
}

int ipc_mach_send_simple(mach_port_t send, const char *payload, unsigned timeout_ms)
{
    ipc_mach_simple_msg_t m;
    kern_return_t kr;
    size_t len;

    if (send == MACH_PORT_NULL || payload == NULL) {
        errno = EINVAL;
        return -1;
    }
    len = strlen(payload);
    if (len >= IPC_MACH_PAYLOAD_MAX) {
        errno = EMSGSIZE;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    /* 线上消息只含头 + 实际 payload，且 msgh_size 必须 8 字节对齐
     *（XNU 校验：非对齐 → MACH_SEND_INVALID_HEADER；接收侧需容纳 msg+trailer，pad 不上线） */
    {
        mach_msg_size_t sz =
            offsetof(ipc_mach_simple_msg_t, payload) + (mach_msg_size_t)len + 1;

        m.head.msgh_size = (mach_msg_size_t)((sz + 7) & ~(mach_msg_size_t)7);
    }
    m.head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
    m.head.msgh_remote_port = send;
    m.head.msgh_local_port = MACH_PORT_NULL;
    m.head.msgh_voucher_port = 0;
    m.head.msgh_id = IPC_MACH_SIMPLE_ID;
    memcpy(m.payload, payload, len + 1);
    kr = ipc_mach_msg_send_raw(&m.head, m.head.msgh_size, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    return 0;
}

int ipc_mach_recv_simple(mach_port_t recv, char *buf, size_t cap, unsigned timeout_ms)
{
    ipc_mach_simple_msg_t m;
    kern_return_t kr;

    if (recv == MACH_PORT_NULL || buf == NULL || cap == 0) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    kr = ipc_mach_msg_recv_raw(&m.head, (mach_msg_size_t)sizeof(m), recv, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    if (m.head.msgh_id != IPC_MACH_SIMPLE_ID) {
        mach_msg_destroy(&m.head);
        errno = EPROTO;
        return -1;
    }
    m.payload[IPC_MACH_PAYLOAD_MAX - 1] = '\0';
    snprintf(buf, cap, "%s", m.payload);
    return 0;
}

int ipc_mach_send_ool(mach_port_t send, void *data, size_t len, unsigned timeout_ms)
{
    ipc_mach_ool_msg_t m;
    kern_return_t kr;

    if (send == MACH_PORT_NULL || data == NULL || len == 0) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    m.head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) | MACH_MSGH_BITS_COMPLEX;
    m.head.msgh_size = (mach_msg_size_t)offsetof(ipc_mach_ool_msg_t, rcv_pad);
    m.head.msgh_remote_port = send;
    m.head.msgh_local_port = MACH_PORT_NULL;
    m.head.msgh_voucher_port = 0;
    m.head.msgh_id = IPC_MACH_OOL_ID;
    m.body.msgh_descriptor_count = 1;
    m.ool.address = data;
    m.ool.size = (mach_msg_size_t)len;
    m.ool.deallocate = TRUE; /* 发送侧移交所有权，kernel 发送后回收内存 */
    m.ool.copy = MACH_MSG_VIRTUAL_COPY;
    m.ool.type = MACH_MSG_OOL_DESCRIPTOR;
    kr = ipc_mach_msg_send_raw(&m.head, m.head.msgh_size, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    return 0;
}

int ipc_mach_recv_ool(mach_port_t recv, void **out_data, size_t *out_len, unsigned timeout_ms)
{
    ipc_mach_ool_msg_t m;
    kern_return_t kr;

    if (out_data == NULL || out_len == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    kr = ipc_mach_msg_recv_raw(&m.head, (mach_msg_size_t)sizeof(m), recv, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    if (m.head.msgh_id != IPC_MACH_OOL_ID ||
        (m.head.msgh_bits & MACH_MSGH_BITS_COMPLEX) == 0 ||
        m.body.msgh_descriptor_count < 1) {
        mach_msg_destroy(&m.head);
        errno = EPROTO;
        return -1;
    }
    *out_data = m.ool.address;
    *out_len = m.ool.size;
    return 0;
}

void ipc_mach_ool_release(void *data, size_t len)
{
    if (data != NULL && len > 0) {
        (void)mach_vm_deallocate(mach_task_self(), (mach_vm_address_t)(uintptr_t)data,
                                 (mach_vm_size_t)len);
    }
}

int ipc_mach_send_ool_port(mach_port_t send, mach_port_t port_to_pass,
                           mach_msg_type_name_t disposition, unsigned timeout_ms)
{
    ipc_mach_port_msg_t m;
    kern_return_t kr;

    if (send == MACH_PORT_NULL || port_to_pass == MACH_PORT_NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    m.head.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0) | MACH_MSGH_BITS_COMPLEX;
    m.head.msgh_size = (mach_msg_size_t)offsetof(ipc_mach_port_msg_t, rcv_pad);
    m.head.msgh_remote_port = send;
    m.head.msgh_local_port = MACH_PORT_NULL;
    m.head.msgh_voucher_port = 0;
    m.head.msgh_id = IPC_MACH_PORT_ID;
    m.body.msgh_descriptor_count = 1;
    m.port.name = port_to_pass;
    m.port.disposition = disposition;
    m.port.type = MACH_MSG_PORT_DESCRIPTOR;
    kr = ipc_mach_msg_send_raw(&m.head, m.head.msgh_size, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    return 0;
}

int ipc_mach_recv_ool_port(mach_port_t recv, mach_port_t *out_port,
                           mach_msg_type_name_t *out_disposition, unsigned timeout_ms)
{
    ipc_mach_port_msg_t m;
    kern_return_t kr;

    if (out_port == NULL || out_disposition == NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    kr = ipc_mach_msg_recv_raw(&m.head, (mach_msg_size_t)sizeof(m), recv, timeout_ms);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    if (m.head.msgh_id != IPC_MACH_PORT_ID ||
        (m.head.msgh_bits & MACH_MSGH_BITS_COMPLEX) == 0 ||
        m.body.msgh_descriptor_count < 1) {
        mach_msg_destroy(&m.head);
        errno = EPROTO;
        return -1;
    }
    *out_port = m.port.name;
    *out_disposition = m.port.disposition;
    return 0; /* right 已入本任务，调用方用完自行 mach_port_deallocate */
}

int ipc_mach_dead_name_arm(mach_port_t watched_send, mach_port_t *notify_recv)
{
    mach_port_t prev = MACH_PORT_NULL;
    kern_return_t kr;

    if (watched_send == MACH_PORT_NULL || notify_recv == NULL) {
        errno = EINVAL;
        return -1;
    }
    kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, notify_recv);
    if (kr != KERN_SUCCESS) {
        errno = (int)kr;
        return -1;
    }
    kr = mach_port_request_notification(mach_task_self(), watched_send, MACH_NOTIFY_DEAD_NAME,
                                        1, *notify_recv, MACH_MSG_TYPE_MAKE_SEND_ONCE, &prev);
    if (kr != KERN_SUCCESS) {
        int e = (int)kr;
        (void)mach_port_deallocate(mach_task_self(), *notify_recv);
        errno = e;
        return -1;
    }
    if (prev != MACH_PORT_NULL) {
        (void)mach_port_deallocate(mach_task_self(), prev);
    }
    return 0;
}

int ipc_mach_dead_name_wait(mach_port_t notify_recv, mach_port_name_t *dead_name, unsigned timeout_ms)
{
    union {
        mach_msg_header_t head;
        mach_dead_name_notification_t dn;
        char pad[256];
    } m;
    kern_return_t kr;

    if (notify_recv == MACH_PORT_NULL) {
        errno = EINVAL;
        return -1;
    }
    memset(&m, 0, sizeof(m));
    kr = ipc_mach_msg_recv_raw(&m.head, (mach_msg_size_t)sizeof(m), notify_recv, timeout_ms);
    if (kr != KERN_SUCCESS) {
        ipc_out("[PROBE] dead_name_wait kr=0x%x (%s)\n", (unsigned)kr, ipc_format_last_errno());
        errno = (int)kr;
        return -1;
    }
    ipc_out("[PROBE] dead_name_wait got msg: id=0x%x bits=0x%x size=%u\n",
            (unsigned)m.head.msgh_id, (unsigned)m.head.msgh_bits, (unsigned)m.head.msgh_size);
    /* mach_port_destroy 销毁 receive right 时内核发送 PORT_DELETED(0x41)/
     * PORT_DESTROYED(0x42) 家族通知（CI 实证 id=0x41）；DEAD_NAME(0x45) 为 send right 消亡通知。
     * 三者布局一致（header + not_port），统一提取。 */
    if (m.head.msgh_id != MACH_NOTIFY_DEAD_NAME &&
        m.head.msgh_id != MACH_NOTIFY_PORT_DELETED &&
        m.head.msgh_id != MACH_NOTIFY_PORT_DESTROYED) {
        mach_msg_destroy(&m.head);
        errno = EPROTO;
        return -1;
    }
    if (dead_name != NULL) {
        *dead_name = m.dn.not_port;
    }
    mach_msg_destroy(&m.head); /* 释放通知携带的 dead-name right */
    return 0;
}

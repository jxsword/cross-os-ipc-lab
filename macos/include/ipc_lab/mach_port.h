#ifndef IPC_LAB_MACH_PORT_H
#define IPC_LAB_MACH_PORT_H

/* M01: Mach port / mach_msg（调研档 §2）。 */

#include "ipc_lab/common.h"

#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach/notify.h>

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

#define IPC_MACH_SIMPLE_ID   0x1A001001
#define IPC_MACH_OOL_ID      0x1A001002
#define IPC_MACH_PORT_ID     0x1A001003
#define IPC_MACH_PAYLOAD_MAX 512

typedef struct {
    mach_msg_header_t head;
    char payload[IPC_MACH_PAYLOAD_MAX];
    char rcv_pad[128]; /* 接收侧容纳 kernel trailer */
} ipc_mach_simple_msg_t;

typedef struct {
    mach_msg_header_t head;
    mach_msg_body_t body;
    mach_msg_ool_descriptor_t ool;
    char rcv_pad[128];
} ipc_mach_ool_msg_t;

typedef struct {
    mach_msg_header_t head;
    mach_msg_body_t body;
    mach_msg_port_descriptor_t port;
    char rcv_pad[128];
} ipc_mach_port_msg_t;

/* 创建 receive right 并 insert send right（recv/send 为同名 port，双权利并存）。 */
int ipc_mach_port_create_pair(mach_port_t *recv, mach_port_t *send);

/* 设置 receive 队列上限（MACH_PORT_LIMITS_INFO）。 */
int ipc_mach_port_set_qlimit(mach_port_t recv, mach_port_msgcount_t qlimit);

/*
 * 内联消息（NUL 结尾 payload，线上尺寸=头+实际 payload 且 8 字节对齐）。
 * timeout_ms == 0 表示 MACH_MSG_TIMEOUT_NONE：满队列时**无限阻塞**
 * （SDK 26 无 MACH_SEND_Q_FULL 立即报错路径，CI 实证）；
 * timeout_ms > 0 时满队列返回 MACH_SEND_TIMED_OUT。
 */
int ipc_mach_send_simple(mach_port_t send, const char *payload, unsigned timeout_ms);
int ipc_mach_recv_simple(mach_port_t recv, char *buf, size_t cap, unsigned timeout_ms);

/*
 * OOL 数据：发送侧移交内存所有权（deallocate=TRUE，发送后不得再 free）；
 * 接收侧用 ipc_mach_ool_release 释放。
 */
int ipc_mach_send_ool(mach_port_t send, void *data, size_t len, unsigned timeout_ms);
int ipc_mach_recv_ool(mach_port_t recv, void **out_data, size_t *out_len, unsigned timeout_ms);
void ipc_mach_ool_release(void *data, size_t len);

/* OOL port right 传递（disposition 如 MACH_MSG_TYPE_COPY_SEND；接收方获 right 后自行 dealloc）。 */
int ipc_mach_send_ool_port(mach_port_t send, mach_port_t port_to_pass,
                           mach_msg_type_name_t disposition, unsigned timeout_ms);
int ipc_mach_recv_ool_port(mach_port_t recv, mach_port_t *out_port,
                           mach_msg_type_name_t *out_disposition, unsigned timeout_ms);

/* 死名通知：对持有 send right 的 port 注册 MACH_NOTIFY_DEAD_NAME；等待通知（含 dead-name right 释放）。 */
int ipc_mach_dead_name_arm(mach_port_t watched_send, mach_port_t *notify_recv);
int ipc_mach_dead_name_wait(mach_port_t notify_recv, mach_port_name_t *dead_name, unsigned timeout_ms);

#endif /* IPC_LAB_MACH_PORT_H */

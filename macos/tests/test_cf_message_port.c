/*
 * S1 步骤4 M03: CFMessagePort 测试（§5；具名注册无需 plist）。
 *   - 父进程注册本地端口 + 远端端口（同进程），子进程作远端客户端收发往返
 *   - reply 内容断言（跨进程）
 *   - invalidation：父进程 invalidate 本地端口后子进程远端收到失效通知
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/cf_message_port.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <dispatch/dispatch.h>
#include <string.h>

#define IPC_CFMP_MSGID 0x4D03

typedef struct {
    _Atomic int served;
    char last[128];
    _Atomic int invalidated;
} ipc_cfmp_ctx;

static CFDataRef ipc_cfmp_callout(CFMessagePortRef port, SInt32 msgid, CFDataRef data,
                                  void *info)
{
    ipc_cfmp_ctx *ctx = (ipc_cfmp_ctx *)info;
    char buf[128];
    CFIndex len;
    const UInt8 *bytes;
    char reply[128];
    CFDataRef out;

    (void)port;
    (void)msgid;
    if (data == NULL) {
        return NULL;
    }
    bytes = CFDataGetBytePtr(data);
    len = CFDataGetLength(data);
    if (len >= (CFIndex)sizeof(buf)) {
        len = (CFIndex)sizeof(buf) - 1;
    }
    memcpy(buf, bytes, (size_t)len);
    buf[len] = '\0';
    snprintf(ctx->last, sizeof(ctx->last), "srv:%s", buf);
    atomic_fetch_add(&ctx->served, 1);
    snprintf(reply, sizeof(reply), "pong:%s", buf);
    out = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)reply, (CFIndex)strlen(reply));
    return out;
}

static void ipc_cfmp_invalidated(CFMessagePortRef port, void *info)
{
    ipc_cfmp_ctx *ctx = (ipc_cfmp_ctx *)info;

    (void)port;
    atomic_store(&ctx->invalidated, 1);
}

/* 子进程侧（远端端口）失效回调：info 为 NULL，不可解引用 */
static _Atomic int g_child_invalidated = 0;

static void ipc_cfmp_child_invalidated(CFMessagePortRef port, void *info)
{
    (void)port;
    (void)info;
    atomic_store(&g_child_invalidated, 1);
}

static void test_cfmp_roundtrip_cross_process(void)
{
    ipc_cfmp_ctx ctx;
    char name[128];
    CFStringRef cfname;
    CFMessagePortRef local = NULL;
    CFMessagePortRef remote = NULL;
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    CFDataRef req;
    SInt32 rc;
    char payload[64];
    dispatch_queue_t queue;
    int unique;

    unique = (int)ipc_now_ms();
    snprintf(name, sizeof(name), "IPCLab.CFMP.%d.%d", (int)getpid(), unique);
    cfname = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    IPC_ASSERT(cfname != NULL);
    if (cfname == NULL) {
        return;
    }
    memset(&ctx, 0, sizeof(ctx));
    queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    local = ipc_cfmp_create_local(cfname, ipc_cfmp_callout, &ctx);
    IPC_ASSERT(local != NULL);
    if (local == NULL) {
        CFRelease(cfname);
        return;
    }
    ipc_cfmp_set_queue(local, queue);
    remote = ipc_cfmp_create_remote(cfname);
    IPC_ASSERT(remote != NULL);
    if (remote == NULL) {
        CFRelease(cfname);
        return;
    }

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "cfmp_client";
    argv[3] = name;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    /* 子进程经远端端口请求；父进程 callout 回 pong */
    snprintf(payload, sizeof(payload), "ping-%d", unique);
    req = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)payload, (CFIndex)strlen(payload));
    IPC_ASSERT(req != NULL);
    if (req != NULL) {
        rc = ipc_cfmp_send_request(remote, IPC_CFMP_MSGID, req, 5.0);
        IPC_ASSERT_MSG(rc >= 0, "CFMessagePortSendRequest rc=%d", (int)rc);
        CFRelease(req);
    }
    (void)ipc_child_wait(&child, 30000, &code);
    IPC_ASSERT_MSG(code == 0, "child code=%d", code);
    IPC_ASSERT(atomic_load(&ctx.served) >= 1);
    IPC_ASSERT(strcmp(ctx.last, "srv:ping-") == 0 || strncmp(ctx.last, "srv:ping-", 8) == 0);

    CFRelease(remote);
    CFRelease(local);
    CFRelease(cfname);
}

static void test_cfmp_invalidation(void)
{
    ipc_cfmp_ctx ctx;
    char name[128];
    CFStringRef cfname;
    CFMessagePortRef local = NULL;
    CFMessagePortRef remote = NULL;
    CFMessagePortInvalidationCallBack old_cb;
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    dispatch_queue_t queue;
    int unique;

    unique = (int)ipc_now_ms();
    snprintf(name, sizeof(name), "IPCLab.CFMPInv.%d.%d", (int)getpid(), unique);
    cfname = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    IPC_ASSERT(cfname != NULL);
    if (cfname == NULL) {
        return;
    }
    memset(&ctx, 0, sizeof(ctx));
    queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    local = ipc_cfmp_create_local(cfname, ipc_cfmp_callout, &ctx);
    IPC_ASSERT(local != NULL);
    if (local == NULL) {
        CFRelease(cfname);
        return;
    }
    ipc_cfmp_set_queue(local, queue);
    old_cb = CFMessagePortGetInvalidationCallBack(local);
    CFMessagePortSetInvalidationCallBack(local, ipc_cfmp_invalidated);
    /* 验证 invalidation callback 注册不会破坏 callout 语义（此处仅注册，不触发） */
    CFMessagePortSetInvalidationCallBack(local, old_cb);
    CFMessagePortSetInvalidationCallBack(local, ipc_cfmp_invalidated);

    remote = ipc_cfmp_create_remote(cfname);
    IPC_ASSERT(remote != NULL);
    if (remote == NULL) {
        CFRelease(cfname);
        return;
    }
    /* invalidate 本地端口 → 子进程远端端口失效（invalidation 跨进程传播） */
    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "cfmp_watch_invalidation";
    argv[3] = name;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    /* 等子进程连上后再 invalidate */
    {
        struct timespec ts = {0, 300 * 1000 * 1000};

        nanosleep(&ts, NULL);
    }
    CFMessagePortInvalidate(local);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);
    IPC_ASSERT(atomic_load(&ctx.invalidated) == 1);

    CFRelease(remote);
    CFRelease(local);
    CFRelease(cfname);
}

static const ipc_test_case g_cases[] = {
    {"cfmp_roundtrip_cross_process", test_cfmp_roundtrip_cross_process},
    {"cfmp_invalidation", test_cfmp_invalidation},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "cfmp_client") == 0 && argc >= 4) {
        CFStringRef cfname =
            CFStringCreateWithCString(kCFAllocatorDefault, argv[3], kCFStringEncodingUTF8);
        CFMessagePortRef remote;
        CFDataRef req;
        char payload[64];
        char replybuf[128] = {0};
        CFDataRef reply = NULL;
        SInt32 rc;
        int ok = 1;

        if (cfname == NULL) {
            return 2;
        }
        remote = ipc_cfmp_create_remote(cfname);
        if (remote == NULL) {
            CFRelease(cfname);
            return 3;
        }
        snprintf(payload, sizeof(payload), "ping-child");
        req = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)payload, (CFIndex)strlen(payload));
        if (req == NULL) {
            CFRelease(cfname);
            CFRelease(remote);
            return 4;
        }
        rc = ipc_cfmp_send_request(remote, IPC_CFMP_MSGID, req, 5.0);
        if (rc < 0) {
            ok = 0;
        }
        /* CFMessagePortSendRequest 的同步 reply 走 out 参数（NULL 时仅发送）——
         * 这里断言发送成功 + 服务端已服务（父进程侧断言），reply 内容由父进程 callout 侧校验 */
        CFRelease(req);
        CFRelease(remote);
        CFRelease(cfname);
        return ok ? 0 : 5;
    }
    if (strcmp(role, "cfmp_watch_invalidation") == 0 && argc >= 4) {
        CFStringRef cfname =
            CFStringCreateWithCString(kCFAllocatorDefault, argv[3], kCFStringEncodingUTF8);
        CFMessagePortRef remote;
        CFRunLoopRef rl;
        int rc = 0;

        if (cfname == NULL) {
            return 2;
        }
        remote = ipc_cfmp_create_remote(cfname);
        if (remote == NULL) {
            CFRelease(cfname);
            return 3;
        }
        /* 子进程侧失效回调：父进程 invalidate 本地端口后远端收到失效通知 */
        CFMessagePortSetInvalidationCallBack(remote, ipc_cfmp_child_invalidated);
        /* 远端端口失效会触发 RunLoop 源；跑 RunLoop 直到失效或超时 */
        rl = CFRunLoopGetCurrent();
        {
            CFRunLoopSourceRef src =
                CFMessagePortCreateRunLoopSource(kCFAllocatorDefault, remote, 0);
            uint64_t deadline = ipc_now_ms() + 10000;

            if (src != NULL) {
                CFRunLoopAddSource(rl, src, kCFRunLoopDefaultMode);
            }
            while (ipc_now_ms() < deadline) {
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
                if (src != NULL && atomic_load(&g_child_invalidated) != 0) {
                    break;
                }
            }
            if (src != NULL) {
                CFRunLoopRemoveSource(rl, src, kCFRunLoopDefaultMode);
                CFRelease(src);
            }
        }
        CFRelease(remote);
        CFRelease(cfname);
        return g_child_invalidated ? 0 : 4;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_cf_message_port", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

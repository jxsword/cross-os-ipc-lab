/*
 * S1 步骤4 M04: 分布式通知测试（§5；distnoted）。
 *   - 子进程 post 具名通知（含唯一 payload 的 userInfo）
 *   - 父进程 RunLoop 观察者收到通知并断言 name/userInfo
 *   - 观察者注销后不再收到（负向断言）
 * 子进程角色经 --child 分派（harness）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/cf_notify.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <string.h>

typedef struct {
    _Atomic int received;
    char name[64];
    char payload[64];
} ipc_cfnd_ctx;

static void ipc_cfnd_observer(CFNotificationCenterRef center, void *observer,
                              CFStringRef name, const void *object, CFDictionaryRef userInfo)
{
    ipc_cfnd_ctx *ctx = (ipc_cfnd_ctx *)observer;
    CFStringRef payload_key;
    CFTypeRef val;

    (void)center;
    (void)object;
    if (name != NULL) {
        CFStringGetCString(name, ctx->name, sizeof(ctx->name), kCFStringEncodingUTF8);
    }
    payload_key = CFStringCreateWithCString(kCFAllocatorDefault, "payload", kCFStringEncodingUTF8);
    val = (userInfo != NULL) ? CFDictionaryGetValue(userInfo, payload_key) : NULL;
    if (val != NULL && CFGetTypeID(val) == CFStringGetTypeID()) {
        CFStringGetCString((CFStringRef)val, ctx->payload, sizeof(ctx->payload),
                          kCFStringEncodingUTF8);
    }
    CFRelease(payload_key);
    atomic_store(&ctx->received, 1);
}

static void test_distributed_notification(void)
{
    ipc_cfnd_ctx ctx;
    CFNotificationCenterRef center;
    char name[128];
    CFStringRef cfname;
    CFMutableDictionaryRef info;
    CFStringRef payload_key;
    CFStringRef payload_val;
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    uint64_t deadline;
    int unique;

    unique = (int)ipc_now_ms();
    snprintf(name, sizeof(name), "IPCLab.DistNotify.%d.%d", (int)getpid(), unique);
    cfname = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    IPC_ASSERT(cfname != NULL);
    if (cfname == NULL) {
        return;
    }
    memset(&ctx, 0, sizeof(ctx));
    center = CFNotificationCenterGetDistributedCenter();
    IPC_ASSERT(center != NULL);
    if (center == NULL) {
        CFRelease(cfname);
        return;
    }
    ipc_cfnd_add_observer(center, &ctx, ipc_cfnd_observer, cfname,
                          (CFNotificationSuspensionBehavior)0); /* Deliver 语义 */

    payload_key = CFStringCreateWithCString(kCFAllocatorDefault, "payload", kCFStringEncodingUTF8);
    payload_val = CFStringCreateWithCString(kCFAllocatorDefault, "dist-notify-中文",
                                            kCFStringEncodingUTF8);
    info = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
    CFDictionarySetValue(info, payload_key, payload_val);

    IPC_ASSERT(ipc_self_path(self, sizeof(self)) == 0);
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "distnotify_poster";
    argv[3] = name;
    argv[4] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);

    /* RunLoop 轮询等待观察者回调（最长 10s） */
    deadline = ipc_now_ms() + 10000;
    while (atomic_load(&ctx.received) == 0 && ipc_now_ms() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
    }
    IPC_ASSERT_MSG(atomic_load(&ctx.received) == 1, "notification not observed in 10s");
    IPC_ASSERT(strcmp(ctx.name, name) == 0);
    IPC_ASSERT(strcmp(ctx.payload, "dist-notify-中文") == 0);

    /* 注销后不再收到（负向）：post 另一个未注册的名字，观察者不应触发 */
    atomic_store(&ctx.received, 0);
    {
        char other[128];
        CFStringRef othername;

        snprintf(other, sizeof(other), "%s.unregistered", name);
        othername = CFStringCreateWithCString(kCFAllocatorDefault, other, kCFStringEncodingUTF8);
        if (othername != NULL) {
            ipc_cfnd_post_notification(center, othername, info);
            CFRelease(othername);
        }
    }
    {
        uint64_t end = ipc_now_ms() + 1500;

        while (ipc_now_ms() < end) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
        }
    }
    IPC_ASSERT_MSG(atomic_load(&ctx.received) == 0, "observer removed but still notified");

    CFNotificationCenterRemoveObserver(center, &ctx, NULL, NULL);
    CFRelease(info);
    CFRelease(payload_val);
    CFRelease(payload_key);
    CFRelease(cfname);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0 && code == 0,
                   "child code=%d", code);
}

static const ipc_test_case g_cases[] = {
    {"distributed_notification", test_distributed_notification},
};

static int run_child_role(int argc, char **argv)
{
    const char *role = argv[2];

    if (strcmp(role, "distnotify_poster") == 0 && argc >= 4) {
        CFNotificationCenterRef center = CFNotificationCenterGetDistributedCenter();
        CFStringRef cfname =
            CFStringCreateWithCString(kCFAllocatorDefault, argv[3], kCFStringEncodingUTF8);
        CFStringRef key =
            CFStringCreateWithCString(kCFAllocatorDefault, "payload", kCFStringEncodingUTF8);
        CFStringRef val =
            CFStringCreateWithCString(kCFAllocatorDefault, "dist-notify-中文", kCFStringEncodingUTF8);
        CFMutableDictionaryRef info;
        int rc = 0;

        if (center == NULL || cfname == NULL || key == NULL || val == NULL) {
            rc = 2;
        } else {
            info = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
            CFDictionarySetValue(info, key, val);
            ipc_cfnd_post_notification(center, cfname, info);
            CFRelease(info);
        }
        if (key != NULL) {
            CFRelease(key);
        }
        if (val != NULL) {
            CFRelease(val);
        }
        if (cfname != NULL) {
            CFRelease(cfname);
        }
        return rc;
    }
    return 99;
}

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        return run_child_role(argc, argv);
    }
    ipc_test_init("test_cf_notify", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

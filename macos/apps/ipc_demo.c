/*
 * 统一演示（对齐 win/ubuntu 的 ipc_demo）：串跑 S1+S2 已实现机制。
 * 用法：ipc_demo          —— 依次演示各机制（子进程角色经 --child 分派）
 *       ipc_demo --list   —— 列出机制
 * XPC/launchd 演示需 launchd 服务注册，headless 环境以 SKIP 提示（原理见 README）。
 * S2：fileport / MIG（mig 可用时经 IPC_DEMO_HAS_MIG 启用）/ Pasteboard / Apple Events。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/af_unix_ipc.h"
#include "ipc_lab/apple_events.h"
#include "ipc_lab/cf_message_port.h"
#include "ipc_lab/cf_notify.h"
#include "ipc_lab/fileport.h"
#include "ipc_lab/kqueue_ipc.h"
#include "ipc_lab/mach_port.h"
#include "ipc_lab/pasteboard.h"
#include "ipc_lab/pipe_fifo.h"
#include "ipc_lab/posix_shm.h"
#include "ipc_lab/sysv_shm.h"

#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <string.h>
#include <sys/socket.h>

#ifdef IPC_DEMO_HAS_MIG
#include "ipc_mig_user.h"
#include "ipc_mig_server.h"

#include <pthread.h>
#endif

static void demo_pipe(void)
{
    int fds[2];
    char buf[64];

    ipc_out("[pipe] ");
    if (ipc_pipe_create(fds) != 0) {
        ipc_out("create failed: %s\n", ipc_format_last_errno());
        return;
    }
    ipc_write_full(fds[1], "demo-pipe", 9);
    ipc_read_full(fds[0], buf, 9);
    ipc_out("roundtrip '%s' %s\n", buf, strcmp(buf, "demo-pipe") == 0 ? "OK" : "MISMATCH");
    close(fds[0]);
    close(fds[1]);
}

static void demo_fifo(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX];
    char self[IPC_LAB_PATH_MAX];
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    int rfd;
    char buf[64];

    ipc_out("[fifo] ");
    if (ipc_create_temp_dir(dir, sizeof(dir), "DemoFifo") != 0) {
        ipc_out("mkdtemp failed\n");
        return;
    }
    snprintf(path, sizeof(path), "%s/d.fifo", dir);
    if (ipc_fifo_create(path) != 0) {
        ipc_out("mkfifo failed: %s\n", ipc_format_last_errno());
        goto out;
    }
    if (ipc_self_path(self, sizeof(self)) != 0) {
        ipc_out("self path failed\n");
        goto out;
    }
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "demo_fifo_writer";
    argv[3] = path;
    argv[4] = NULL;
    if (ipc_child_spawn(NULL, argv, &child) != 0) {
        ipc_out("spawn failed\n");
        goto out;
    }
    rfd = ipc_fifo_open_reader(path, false);
    if (rfd < 0 || ipc_read_full(rfd, buf, 11) != 0) {
        ipc_out("read failed\n");
    } else {
        buf[11] = '\0';
        ipc_out("roundtrip '%s' %s\n", buf, strcmp(buf, "demo-fifo!") == 0 ? "OK" : "MISMATCH");
    }
    if (rfd >= 0) {
        close(rfd);
    }
    ipc_child_wait(&child, 30000, &code);
out:
    ipc_delete_tree(dir);
}

static void demo_uds(void)
{
    int sv[2];
    char buf[64];

    ipc_out("[af_unix] ");
    if (ipc_unix_socketpair_stream(sv) != 0) {
        ipc_out("socketpair failed\n");
        return;
    }
    ipc_write_full(sv[0], "demo-uds", 9);
    ipc_read_full(sv[1], buf, 9);
    buf[9] = '\0';
    ipc_out("stream roundtrip '%s' %s\n", buf, strcmp(buf, "demo-uds") == 0 ? "OK" : "MISMATCH");
    close(sv[0]);
    close(sv[1]);
}

static void demo_shm_sysv(void)
{
    int shmid = ipc_sysv_shm_create(4096);
    unsigned *mem = NULL;

    ipc_out("[sysv_shm] ");
    if (shmid < 0 || ipc_sysv_shm_attach(shmid, (void **)&mem) != 0) {
        ipc_out("attach failed\n");
        if (shmid >= 0) {
            ipc_sysv_shm_destroy(shmid);
        }
        return;
    }
    mem[0] = 0xDEADBEEFu;
    ipc_out("write/read 0x%08X %s\n", mem[0], mem[0] == 0xDEADBEEFu ? "OK" : "MISMATCH");
    ipc_sysv_shm_detach(mem);
    ipc_sysv_shm_destroy(shmid);
}

static void demo_shm_posix(void)
{
    char name[128];
    int fd = -1;
    unsigned *mem = NULL;

    ipc_out("[posix_shm] ");
    if (ipc_posix_shm_create_unique(name, sizeof(name), "Demo", 4096, &fd) != 0 || fd < 0 ||
        ipc_posix_shm_map(fd, 4096, (void **)&mem) != 0) {
        ipc_out("map failed\n");
        if (fd >= 0) {
            close(fd);
        }
        return;
    }
    mem[0] = 0xCAFEF00Du;
    ipc_out("write/read 0x%08X %s\n", mem[0], mem[0] == 0xCAFEF00Du ? "OK" : "MISMATCH");
    ipc_posix_shm_unmap(mem, 4096);
    ipc_posix_shm_close(fd);
    ipc_posix_shm_unlink(name);
}

static void demo_mach(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    char buf[64];

    ipc_out("[mach] ");
    if (ipc_mach_port_create_pair(&recv, &send) != 0) {
        ipc_out("port create failed\n");
        return;
    }
    if (ipc_mach_send_simple(send, "demo-mach", 5000) != 0 ||
        ipc_mach_recv_simple(recv, buf, sizeof(buf), 5000) != 0) {
        ipc_out("roundtrip failed: %s\n", ipc_format_last_errno());
    } else {
        ipc_out("inline roundtrip '%s' %s\n", buf, strcmp(buf, "demo-mach") == 0 ? "OK" : "MISMATCH");
    }
}

static void demo_kqueue(void)
{
    int kq = -1;
    int fds[2];
    struct kevent64_s ev;

    ipc_out("[kqueue] ");
    kq = ipc_kq_create();
    if (kq < 0 || ipc_pipe_create(fds) != 0 || ipc_kq_add_fd(kq, fds[0]) != 0) {
        ipc_out("setup failed\n");
        if (kq >= 0) {
            close(kq);
        }
        return;
    }
    ipc_write_full(fds[1], "kq", 3);
    if (ipc_kq_wait_event(kq, &ev, 5000) == 1 && ev.filter == EVFILT_READ) {
        ipc_out("EVFILT_READ event %s\n", ev.data >= 3 ? "OK" : "UNEXPECTED");
    } else {
        ipc_out("event wait failed\n");
    }
    close(fds[0]);
    close(fds[1]);
    close(kq);
}

static _Atomic int g_cfmp_served = 0;

static CFDataRef demo_cfmp_callout(CFMessagePortRef port, SInt32 msgid, CFDataRef data, void *info)
{
    char buf[64];
    CFIndex len;
    const UInt8 *bytes;
    CFDataRef out;
    char reply[64];

    (void)port;
    (void)msgid;
    (void)info;
    bytes = CFDataGetBytePtr(data);
    len = CFDataGetLength(data);
    if (len >= (CFIndex)sizeof(buf)) {
        len = (CFIndex)sizeof(buf) - 1;
    }
    memcpy(buf, bytes, (size_t)len);
    buf[len] = '\0';
    snprintf(reply, sizeof(reply), "pong:%s", buf);
    out = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)reply, (CFIndex)strlen(reply));
    atomic_fetch_add(&g_cfmp_served, 1);
    return out;
}

static void demo_cfmp(void)
{
    char name[128];
    CFStringRef cfname;
    CFMessagePortRef local;
    CFMessagePortRef remote;
    dispatch_queue_t queue;
    CFDataRef req;
    SInt32 rc;
    char payload[64];

    ipc_out("[cf_message_port] ");
    snprintf(name, sizeof(name), "IPCLab.DemoCFMP.%d", (int)getpid());
    cfname = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    if (cfname == NULL) {
        ipc_out("cfname failed\n");
        return;
    }
    local = ipc_cfmp_create_local(cfname, demo_cfmp_callout, NULL);
    if (local == NULL) {
        ipc_out("create local failed\n");
        CFRelease(cfname);
        return;
    }
    queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    ipc_cfmp_set_queue(local, queue);
    remote = ipc_cfmp_create_remote(cfname);
    if (remote == NULL) {
        ipc_out("create remote failed\n");
        CFRelease(local);
        CFRelease(cfname);
        return;
    }
    snprintf(payload, sizeof(payload), "ping-%d", (int)getpid());
    req = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)payload, (CFIndex)strlen(payload));
    rc = (req != NULL) ? ipc_cfmp_send_request(remote, 0x4D03, req, 5.0) : -1;
    if (req != NULL) {
        CFRelease(req);
    }
    ipc_out("request rc=%d served=%d %s\n", (int)rc, atomic_load(&g_cfmp_served),
            (rc >= 0 && atomic_load(&g_cfmp_served) >= 1) ? "OK" : "MISMATCH");
    CFRelease(remote);
    CFRelease(local);
    CFRelease(cfname);
}

static _Atomic int g_notify_seen = 0;

static void demo_notify_observer(CFNotificationCenterRef center, void *observer, CFStringRef name,
                               const void *object, CFDictionaryRef userInfo)
{
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    atomic_store(&g_notify_seen, 1);
}

static void demo_distnotify(void)
{
    char name[128];
    char self[IPC_LAB_PATH_MAX];
    CFStringRef cfname;
    CFNotificationCenterRef center;
    CFStringRef key;
    CFStringRef val;
    CFMutableDictionaryRef info;
    char *argv[5];
    ipc_child_process child;
    int code = -1;
    uint64_t deadline;

    ipc_out("[distributed_notification] ");
    snprintf(name, sizeof(name), "IPCLab.DemoNotify.%d", (int)getpid());
    cfname = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    if (cfname == NULL) {
        ipc_out("cfname failed\n");
        return;
    }
    center = CFNotificationCenterGetDistributedCenter();
    if (center == NULL) {
        ipc_out("no distributed center\n");
        CFRelease(cfname);
        return;
    }
    CFNotificationCenterAddObserver(center, &g_notify_seen, demo_notify_observer, cfname, NULL,
                                   CFNotificationSuspensionBehaviorDrop);
    if (ipc_self_path(self, sizeof(self)) != 0) {
        ipc_out("self path failed\n");
        goto out;
    }
    argv[0] = self;
    argv[1] = "--child";
    argv[2] = "demo_notify_poster";
    argv[3] = name;
    argv[4] = NULL;
    if (ipc_child_spawn(NULL, argv, &child) != 0) {
        ipc_out("spawn failed\n");
        goto out;
    }
    deadline = ipc_now_ms() + 10000;
    while (atomic_load(&g_notify_seen) == 0 && ipc_now_ms() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
    }
    ipc_out("observed=%d %s\n", atomic_load(&g_notify_seen),
            atomic_load(&g_notify_seen) == 1 ? "OK" : "TIMEOUT");
    ipc_child_wait(&child, 30000, &code);
out:
    CFNotificationCenterRemoveObserver(center, &g_notify_seen, NULL, NULL);
    CFRelease(cfname);
}

static void demo_xpc(void)
{
    ipc_out("[xpc] SKIP——launchd 服务注册演示需 bootstrap 域（原理见 README 映射表；"
            "自动化验证见 test_xpc_service，CI 已验证通过）\n");
}

/* --- S2 M12: fileport fd↔port 往返 --- */
static void demo_fileport(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char path[IPC_LAB_PATH_MAX * 2];
    int fd1 = -1;
    int fd2 = -1;
    mach_port_t fp = MACH_PORT_NULL;
    char buf[64];

    ipc_out("[fileport] ");
    if (ipc_create_temp_dir(dir, sizeof(dir), "DemoFP") != 0 ||
        snprintf(path, sizeof(path), "%s/d.fp", dir) < 0) {
        ipc_out("tempdir failed\n");
        return;
    }
    fd1 = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd1 < 0 || ipc_write_full(fd1, "fp-demo", 7) != 0) {
        ipc_out("prepare failed: %s\n", ipc_format_last_errno());
        goto out;
    }
    if (ipc_fileport_makeport(fd1, &fp) != 0) {
        ipc_out("makeport unavailable: %s\n", ipc_format_last_errno());
        goto out;
    }
    if (ipc_fileport_makefd(fp, &fd2) != 0) {
        ipc_out("makefd failed: %s\n", ipc_format_last_errno());
        goto out;
    }
    {
        ssize_t n = pread(fd2, buf, 7, 0);

        ipc_out("fd→port→fd roundtrip '%.*s' %s\n", (int)((n > 0) ? n : 0), buf,
                (n == 7 && strncmp(buf, "fp-demo", 7) == 0) ? "OK" : "MISMATCH");
    }
out:
    if (fd2 >= 0) {
        close(fd2);
    }
    if (fd1 >= 0) {
        close(fd1);
    }
    if (MACH_PORT_VALID(fp)) {
        mach_port_deallocate(mach_task_self(), fp);
    }
    ipc_delete_tree(dir);
}

/* --- S2 M11: MIG 生成桩 RPC（mig 可用时编译） --- */
#ifdef IPC_DEMO_HAS_MIG
static void *demo_mig_server_thread(void *arg)
{
    mach_port_t recv = *(mach_port_t *)arg;

    (void)mach_msg_server(ipc_lab_mig_server, 4096, recv, 0);
    return NULL;
}

static void demo_mig(void)
{
    mach_port_t recv = MACH_PORT_NULL;
    mach_port_t send = MACH_PORT_NULL;
    pthread_t th;
    int sum = -1;
    kern_return_t kr;

    ipc_out("[mig] ");
    if (ipc_mach_port_create_pair(&recv, &send) != 0 ||
        pthread_create(&th, NULL, demo_mig_server_thread, &recv) != 0) {
        ipc_out("setup failed\n");
        return;
    }
    (void)pthread_detach(th);
    kr = ipc_mig_cli_ping(send, 40, 2, &sum);
    ipc_out("cli_ping(40,2) kr=0x%x sum=%d %s\n", (unsigned)kr, sum,
            (kr == KERN_SUCCESS && sum == 42) ? "OK" : "FAIL");
}
#endif /* IPC_DEMO_HAS_MIG */

/* --- S2 M15: Pasteboard 私有剪贴板写读 --- */
static void demo_pasteboard(void)
{
    PasteboardRef pb = NULL;
    char buf[64];
    int st;

    ipc_out("[pasteboard] ");
    st = ipc_pb_create_unique(&pb);
    if (st != 0 || pb == NULL) {
        ipc_out("create failed: %d\n", st);
        return;
    }
    st = ipc_pb_write_text(pb, "pb-demo-42");
    if (st != 0) {
        ipc_out("write failed: %d\n", st);
        CFRelease(pb);
        return;
    }
    st = ipc_pb_read_text(pb, buf, sizeof(buf));
    ipc_out("roundtrip '%s' %s\n", (st == 0) ? buf : "(read failed)",
            (st == 0 && strcmp(buf, "pb-demo-42") == 0) ? "OK" : "FAIL");
    CFRelease(pb);
}

/* --- S2 M14: Apple Events 自发（kAENoReply） --- */
static void demo_apple_events(void)
{
    int err = ipc_ae_send_self_nowait(0x6970636C /* 'ipcl' */, 0x7464656D /* 'tdem' */);

    ipc_out("[apple-events] AESendMessage self no-reply err=%d %s\n", err,
            (err == 0) ? "OK" : "(headless/TCC 受限，见 README)");
}

static void (*g_demos[])(void) = {
    demo_pipe,
    demo_fifo,
    demo_uds,
    demo_shm_sysv,
    demo_shm_posix,
    demo_mach,
    demo_kqueue,
    demo_cfmp,
    demo_distnotify,
    demo_xpc,
    demo_fileport,
#ifdef IPC_DEMO_HAS_MIG
    demo_mig,
#endif
    demo_pasteboard,
    demo_apple_events,
};

static const char *g_demo_names[] = {
    "pipe", "fifo", "af_unix", "sysv_shm", "posix_shm", "mach", "kqueue",
    "cf_message_port", "distributed_notification", "xpc",
    "fileport",
#ifdef IPC_DEMO_HAS_MIG
    "mig",
#endif
    "pasteboard", "apple_events",
};

int main(int argc, char **argv)
{
    size_t i;

    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        if (strcmp(argv[2], "demo_fifo_writer") == 0 && argc >= 4) {
            int fd = ipc_fifo_open_writer(argv[3], false);

            if (fd < 0) {
                return 2;
            }
            ipc_write_full(fd, "demo-fifo!", 11);
            close(fd);
            return 0;
        }
        if (strcmp(argv[2], "demo_notify_poster") == 0 && argc >= 4) {
            CFNotificationCenterRef center = CFNotificationCenterGetDistributedCenter();
            CFStringRef cfname =
                CFStringCreateWithCString(kCFAllocatorDefault, argv[3], kCFStringEncodingUTF8);
            CFStringRef key =
                CFStringCreateWithCString(kCFAllocatorDefault, "payload", kCFStringEncodingUTF8);
            CFStringRef val =
                CFStringCreateWithCString(kCFAllocatorDefault, "demo-notify", kCFStringEncodingUTF8);
            CFMutableDictionaryRef info;

            if (center == NULL || cfname == NULL || key == NULL || val == NULL) {
                return 2;
            }
            info = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, NULL, NULL);
            CFDictionarySetValue(info, key, val);
            ipc_cfnd_post_notification(center, cfname, info);
            CFRelease(info);
            CFRelease(val);
            CFRelease(key);
            CFRelease(cfname);
            return 0;
        }
        return 99;
    }
    if (argc >= 2 && strcmp(argv[1], "--list") == 0) {
        ipc_out("mechanisms:");
        for (i = 0; i < IPC_ARRAYSIZE(g_demo_names); i++) {
            ipc_out(" %s", g_demo_names[i]);
        }
        ipc_out("\n");
        return 0;
    }
    ipc_out("==== macOS IPC lab demo ====\n");
    for (i = 0; i < IPC_ARRAYSIZE(g_demos); i++) {
        g_demos[i]();
    }
    ipc_out("==== demo done ====\n");
    return 0;
}

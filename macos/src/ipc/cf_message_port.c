#include "ipc_lab/cf_message_port.h"

CFMessagePortRef ipc_cfmp_create_local(CFStringRef name,
                                        CFMessagePortCallBack callout,
                                        void *info)
{
    CFMessagePortContext cfctx;

    memset(&cfctx, 0, sizeof(cfctx));
    cfctx.info = info; /* 回调/失效回调的用户指针 */
    return CFMessagePortCreateLocal(kCFAllocatorDefault, name, callout, &cfctx, NULL);
}

CFMessagePortRef ipc_cfmp_create_remote(CFStringRef name)
{
    return CFMessagePortCreateRemote(kCFAllocatorDefault, name);
}

SInt32 ipc_cfmp_send_request(CFMessagePortRef remote, SInt32 msgid,
                             CFDataRef data, CFTimeInterval timeout)
{
    if (remote == NULL) {
        return -1;
    }
    return CFMessagePortSendRequest(remote, msgid, data, timeout, timeout, NULL,
                                    (CFDataRef *)NULL);
}

void ipc_cfmp_set_queue(CFMessagePortRef port, dispatch_queue_t queue)
{
    if (port == NULL || queue == NULL) {
        return;
    }
    CFMessagePortSetDispatchQueue(port, queue);
}

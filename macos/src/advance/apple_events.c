/*
 * M14: Apple Events 封装（AESendMessage 自发自收 no-reply 路径）。
 * 完整 handler 往返需目标进程事件循环（GUI/AEM pump），headless runner
 * 不可得 —— 发送失败（procNotFound/TCC 等）由测试侧 skip 并留档错误码。
 */

#include "ipc_lab/apple_events.h"

int ipc_ae_send_self_nowait(unsigned class_4cc, unsigned id_4cc)
{
    ProcessSerialNumber psn;
    AEAddressDesc target;
    AppleEvent event;
    OSErr err;

    psn.highLongOfPSN = 0;
    psn.lowLongOfPSN = kCurrentProcess;

    err = AECreateDesc(typeProcessSerialNumber, &psn, sizeof(psn), &target);
    if (err != noErr) {
        return (int)err;
    }
    err = AECreateAppleEvent((AEEventClass)class_4cc, (AEEventID)id_4cc, &target,
                             kAutoGenerateReturnID, kAnyTransactionID, &event);
    (void)AEDisposeDesc(&target);
    if (err != noErr) {
        return (int)err;
    }
    err = AESendMessage(&event, NULL, kAENoReply, kAEDefaultTimeout);
    (void)AEDisposeDesc(&event);
    return (int)err;
}

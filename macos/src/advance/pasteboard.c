/*
 * M15: Pasteboard 封装（Carbon HIToolbox C API）。
 * kPasteboardUnique 私有剪贴板；flavor 用 UTI 字符串 public.utf8-plain-text。
 * CI 实证（SDK 26）：Pasteboard.h 不再导出 kPasteboardUnique 常量 →
 * 按 Apple 历史文档值本地定义（"Apple CFPasteboard unique"），行为一致。
 */

#include "ipc_lab/pasteboard.h"

#include <string.h>

#ifndef kPasteboardUnique
#define kPasteboardUnique CFSTR("Apple CFPasteboard unique")
#endif

int ipc_pb_create_unique(PasteboardRef *pb)
{
    if (pb == NULL) {
        return paramErr;
    }
    return (int)PasteboardCreate(kPasteboardUnique, pb);
}

int ipc_pb_write_text(PasteboardRef pb, const char *text)
{
    CFDataRef data;
    OSStatus st;

    if (pb == NULL || text == NULL) {
        return paramErr;
    }
    st = PasteboardClear(pb);
    if (st != noErr) {
        return (int)st;
    }
    data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)text, (CFIndex)strlen(text));
    if (data == NULL) {
        return (int)memFullErr;
    }
    st = PasteboardPutItemFlavor(pb, (PasteboardItemID)1,
                                 CFSTR("public.utf8-plain-text"), data, 0);
    CFRelease(data);
    return (int)st;
}

int ipc_pb_read_text(PasteboardRef pb, char *buf, size_t cap)
{
    ItemCount count = 0;
    PasteboardItemID item = NULL;
    CFDataRef data = NULL;
    CFIndex len;
    OSStatus st;

    if (pb == NULL || buf == NULL || cap == 0) {
        return paramErr;
    }
    (void)PasteboardSynchronize(pb);
    st = PasteboardGetItemCount(pb, &count);
    if (st != noErr) {
        return (int)st;
    }
    if (count < 1) {
        return -1; /* 空剪贴板 */
    }
    st = PasteboardGetItemIdentifier(pb, 1, &item);
    if (st != noErr) {
        return (int)st;
    }
    st = PasteboardCopyItemFlavorData(pb, item, CFSTR("public.utf8-plain-text"), &data);
    if (st != noErr) {
        return (int)st;
    }
    len = CFDataGetLength(data);
    if ((size_t)len >= cap) {
        len = (CFIndex)(cap - 1);
    }
    memcpy(buf, CFDataGetBytePtr(data), (size_t)len);
    buf[len] = '\0';
    CFRelease(data);
    return 0;
}

unsigned long ipc_pb_sequence(PasteboardRef pb)
{
    if (pb == NULL) {
        return 0;
    }
    return (unsigned long)PasteboardSynchronize(pb);
}

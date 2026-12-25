#include "ipc_lab/cf_notify.h"

void ipc_cfnd_add_observer(CFNotificationCenterRef center, const void *observer,
                           CFNotificationCallback callBack, CFStringRef name,
                           CFNotificationSuspensionBehavior suspensionBehavior)
{
    if (center == NULL || observer == NULL || callBack == NULL) {
        return;
    }
    CFNotificationCenterAddObserver(center, observer, callBack, name, NULL,
                                   suspensionBehavior);
}

void ipc_cfnd_post_notification(CFNotificationCenterRef center, CFStringRef name,
                                CFDictionaryRef userInfo)
{
    if (center == NULL || name == NULL) {
        return;
    }
    CFNotificationCenterPostNotification(center, name, NULL, userInfo, true);
}

/* Fixed GUIDs for the COM LocalServer test (M14). The interface IIDs come
 * from the MIDL-generated ipc_lab_com_i.c; the class CLSID is defined here
 * so the build does not depend on MIDL's coclass emission quirks. */
#include "ipc_lab/com_ipc.h"

#include <ole2.h>

const CLSID CLSID_IPC_LabCom = {
    0x9c0d1e2f, 0x3a4b, 0x4c5d, { 0x8e, 0x9f, 0x0a, 0x1b, 0x2c, 0x3d, 0x4e, 0x5f }
};

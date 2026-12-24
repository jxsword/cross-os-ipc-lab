#ifndef IPC_LAB_SHARED_MEMORY_H
#define IPC_LAB_SHARED_MEMORY_H

#include "ipc_lab/common.h"

#ifdef __cplusplus
#error "This project is pure C17; C++ is not allowed."
#endif

/* A named section/file-mapping plus its first mapped view (M03). */
typedef struct ipc_section {
    HANDLE mapping;
    void *view;
    SIZE_T map_size;
} ipc_section;

/* Creates a pagefile-backed section and maps the whole object. */
BOOL ipc_section_create(const wchar_t *name, SIZE_T size,
                        const SECURITY_ATTRIBUTES *sa, ipc_section *out, DWORD *err_out);

/* Opens an existing named section and maps view_size bytes (0 = whole object). */
BOOL ipc_section_open(const wchar_t *name, DWORD desired_access, SIZE_T view_size,
                      ipc_section *out, DWORD *err_out);

/* Maps an additional view of an existing section handle. */
BOOL ipc_section_map_view(HANDLE mapping, DWORD desired_access, DWORD offset_low,
                          SIZE_T view_size, void **view_out, DWORD *err_out);

void ipc_section_unmap(void *view);
void ipc_section_close(ipc_section *section);

/* SDDL / SID helpers for explicit DACL tests. */
BOOL ipc_current_user_sid_string(wchar_t *buf, size_t cap, DWORD *err_out);
BOOL ipc_current_user_only_sddl(wchar_t *buf, size_t cap, DWORD *err_out);
BOOL ipc_make_sd_from_sddl(const wchar_t *sddl, PSECURITY_DESCRIPTOR *sd_out, DWORD *err_out);
BOOL ipc_query_object_sddl(HANDLE obj, wchar_t *buf, size_t cap, DWORD *err_out);

#endif /* IPC_LAB_SHARED_MEMORY_H */

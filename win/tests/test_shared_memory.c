/*
 * M03: pagefile-backed named sections, file-backed mappings and view
 * protections (PAGE_READWRITE / PAGE_READONLY / PAGE_WRITECOPY), plus
 * namespace/DACL probes for Local\ vs Global\.
 */
#include "ipc_lab/common.h"
#include "ipc_lab/elevation.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/shared_memory.h"
#include "ipc_lab/sync_objects.h"
#include "ipc_lab/test.h"

#define SECTION_SIZE (2u * 1024u * 1024u)
#define WRITE_SIZE (1536u * 1024u)

static unsigned char section_pattern(size_t offset)
{
    return (unsigned char)((offset * 131u + 7u) & 0xFFu);
}

/* ------------------------------------------------------------------------- */
/* Child roles                                                               */
/* ------------------------------------------------------------------------- */

static int child_section_writer(int argc, wchar_t **argv)
{
    HANDLE hMap;
    HANDLE hReady;
    HANDLE hDone;
    unsigned char *view;
    size_t i;
    DWORD err = 0;
    DWORD w;

    if (argc < 6) {
        return 2;
    }
    hMap = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, argv[3]);
    if (hMap == NULL) {
        return 10;
    }
    view = (unsigned char *)MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    if (view == NULL) {
        CloseHandle(hMap);
        return 11;
    }
    hReady = ipc_event_open(argv[4], &err);
    if (hReady == NULL) {
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 12;
    }
    hDone = ipc_event_open(argv[5], &err);
    if (hDone == NULL) {
        CloseHandle(hReady);
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 13;
    }

    /* Write 1.5 MiB of deterministic data into the shared section. */
    for (i = 0; i < WRITE_SIZE; i++) {
        view[i] = section_pattern(i);
    }
    if (!ipc_event_signal(hReady, &err)) {
        CloseHandle(hDone);
        CloseHandle(hReady);
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 14;
    }
    w = ipc_wait(hDone, 5000, &err);
    if (w != WAIT_OBJECT_0) {
        CloseHandle(hDone);
        CloseHandle(hReady);
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 15;
    }
    /* The parent writes 0x5A at WRITE_SIZE after validating our data. */
    if (view[WRITE_SIZE] != 0x5A) {
        CloseHandle(hDone);
        CloseHandle(hReady);
        UnmapViewOfFile(view);
        CloseHandle(hMap);
        return 16;
    }
    CloseHandle(hDone);
    CloseHandle(hReady);
    UnmapViewOfFile(view);
    CloseHandle(hMap);
    return 0;
}

static int child_filemap_copy(int argc, wchar_t **argv)
{
    HANDLE hMap;
    volatile unsigned int *view;

    if (argc < 4) {
        return 2;
    }
    hMap = OpenFileMappingW(FILE_MAP_COPY, FALSE, argv[3]);
    if (hMap == NULL) {
        return 10;
    }
    view = (volatile unsigned int *)MapViewOfFile(hMap, FILE_MAP_COPY, 0, 0, 4096);
    if (view == NULL) {
        CloseHandle(hMap);
        return 11;
    }
    if (view[0] != 0x11223344u) {
        UnmapViewOfFile((LPCVOID)view);
        CloseHandle(hMap);
        return 12;
    }
    /* Private write: must be visible to this view but never to the parent/file. */
    view[0] = 0x55667788u;
    if (view[0] != 0x55667788u) {
        UnmapViewOfFile((LPCVOID)view);
        CloseHandle(hMap);
        return 13;
    }
    UnmapViewOfFile((LPCVOID)view);
    CloseHandle(hMap);
    return 0;
}

static int child_main(int argc, wchar_t **argv)
{
    if (argc < 3) {
        return 2;
    }
    if (wcscmp(argv[2], L"section_writer") == 0) {
        return child_section_writer(argc, argv);
    }
    if (wcscmp(argv[2], L"filemap_copy_child") == 0) {
        return child_filemap_copy(argc, argv);
    }
    ipc_out("test_shared_memory: unknown child role %ls\n", argv[2]);
    return 2;
}

/* ------------------------------------------------------------------------- */
/* Parent test cases                                                         */
/* ------------------------------------------------------------------------- */

static void pagefile_section_cross_process(void)
{
    wchar_t base[64];
    wchar_t map_name[160];
    wchar_t ready_base[64];
    wchar_t ready_name[160];
    wchar_t done_base[64];
    wchar_t done_name[160];
    wchar_t args[600];
    ipc_section section;
    HANDLE hReady = NULL;
    HANDLE hDone = NULL;
    ipc_child_process child;
    DWORD err = 0;
    DWORD code = 0;
    DWORD w;
    unsigned char *view;
    size_t i;
    size_t mismatch = WRITE_SIZE;
    size_t zero_mismatch = WRITE_SIZE;
    void *view2 = NULL;
    BOOL flushed;

    ZeroMemory(&section, sizeof(section));
    ZeroMemory(&child, sizeof(child));

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabShare");
    swprintf(map_name, IPC_ARRAYSIZE(map_name), L"Local\\%ls", base);
    ipc_make_unique_name(ready_base, IPC_ARRAYSIZE(ready_base), L"IPCLabShareReady");
    swprintf(ready_name, IPC_ARRAYSIZE(ready_name), L"Local\\%ls", ready_base);
    ipc_make_unique_name(done_base, IPC_ARRAYSIZE(done_base), L"IPCLabShareDone");
    swprintf(done_name, IPC_ARRAYSIZE(done_name), L"Local\\%ls", done_base);
    swprintf(args, IPC_ARRAYSIZE(args), L"--child section_writer %ls %ls %ls",
             map_name, ready_name, done_name);

    if (!IPC_ASSERT_MSG(ipc_section_create(map_name, SECTION_SIZE, NULL, &section, &err),
                        "CreateFileMappingW(pagefile 2MiB) failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    memset(section.view, 0, SECTION_SIZE);
    hReady = ipc_event_create(ready_name, TRUE, FALSE, &err);
    if (!IPC_ASSERT_MSG(hReady != NULL, "create ready event failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    hDone = ipc_event_create(done_name, TRUE, FALSE, &err);
    if (!IPC_ASSERT_MSG(hDone != NULL, "create done event failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn section_writer failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    w = ipc_wait(hReady, 10000, &err);
    if (!IPC_ASSERT_MSG(w == WAIT_OBJECT_0, "section_writer did not signal ready: wait=%lu err=%lu",
                        (unsigned long)w, (unsigned long)err)) {
        goto cleanup;
    }

    view = (unsigned char *)section.view;
    for (i = 0; i < WRITE_SIZE; i++) {
        if (view[i] != section_pattern(i)) {
            mismatch = i;
            break;
        }
    }
    IPC_ASSERT_MSG(mismatch == WRITE_SIZE,
                   "shared section pattern mismatch at offset %llu (got 0x%02X)",
                   (unsigned long long)mismatch,
                   (mismatch < WRITE_SIZE) ? (unsigned)view[mismatch] : 0u);
    for (i = WRITE_SIZE; i < SECTION_SIZE; i++) {
        if (view[i] != 0) {
            zero_mismatch = i;
            break;
        }
    }
    IPC_ASSERT_MSG(zero_mismatch == WRITE_SIZE,
                   "shared section unexpected data past write area at offset %llu",
                   (unsigned long long)zero_mismatch);
    flushed = FlushViewOfFile(section.view, 0);
    ipc_out("section: FlushViewOfFile(2MiB pagefile view)=%d err=%lu\n",
            flushed ? 1 : 0, (unsigned long)GetLastError());

    /* Mark a byte past the child's write area, then let the child check it. */
    view[WRITE_SIZE] = 0x5A;
    if (!IPC_ASSERT_MSG(ipc_event_signal(hDone, &err), "signal done failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 10000, &code, &err),
                        "section_writer did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    IPC_ASSERT_MSG(code == 0, "section_writer failed: exit=%lu", (unsigned long)code);

    /* Offset view: map the second MiB and check aliasing of the same pages. */
    if (IPC_ASSERT_MSG(ipc_section_map_view(section.mapping, FILE_MAP_READ, 1024u * 1024u,
                                            1024u * 1024u, &view2, &err),
                       "MapViewOfFile(offset 1MiB, 1MiB) failed: %lu (%ls)",
                       (unsigned long)err, ipc_format_win32(err))) {
        const unsigned char *v2 = (const unsigned char *)view2;
        IPC_ASSERT_MSG(v2[0] == section_pattern(1024u * 1024u),
                       "offset view pattern mismatch at 0: got 0x%02X",
                       (unsigned)v2[0]);
        IPC_ASSERT_MSG(v2[WRITE_SIZE - 1024u * 1024u] == 0x5A,
                       "offset view should alias parent marker at 0.5MiB, got 0x%02X",
                       (unsigned)v2[WRITE_SIZE - 1024u * 1024u]);
        ipc_section_unmap(view2);
        view2 = NULL;
    }

    /* Unaligned view offset must fail with ERROR_MAPPED_ALIGNMENT. */
    if (IPC_ASSERT_MSG(!ipc_section_map_view(section.mapping, FILE_MAP_READ, 123, 1,
                                            &view2, &err),
                       "MapViewOfFile with unaligned offset should fail")) {
        ipc_out("section: unaligned view offset error=%lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        IPC_ASSERT_MSG(err == ERROR_MAPPED_ALIGNMENT,
                       "expected ERROR_MAPPED_ALIGNMENT(1132), got %lu", (unsigned long)err);
    } else {
        ipc_section_unmap(view2);
        view2 = NULL;
    }

    /* A view larger than the section must fail. */
    view2 = NULL;
    err = 0;
    if (!ipc_section_map_view(section.mapping, FILE_MAP_READ, 0, SECTION_SIZE * 2,
                              &view2, &err)) {
        ipc_out("section: oversized view rejected error=%lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        IPC_ASSERT(view2 == NULL);
        IPC_ASSERT(err != ERROR_SUCCESS);
    } else {
        IPC_ASSERT_MSG(FALSE, "MapViewOfFile larger than the section should fail");
        ipc_section_unmap(view2);
        view2 = NULL;
    }

cleanup:
    if (view2 != NULL) {
        ipc_section_unmap(view2);
    }
    ipc_child_close(&child);
    if (hReady != NULL) {
        CloseHandle(hReady);
    }
    if (hDone != NULL) {
        CloseHandle(hDone);
    }
    ipc_section_close(&section);
}

static void file_backed_mapping_view_protections(void)
{
    wchar_t dir[512];
    wchar_t file_path[640];
    wchar_t base[64];
    wchar_t map_name[160];
    wchar_t args[320];
    ipc_child_process child;
    HANDLE hFile = INVALID_HANDLE_VALUE;
    HANDLE hMap = NULL;
    HANDLE hReadMap = NULL;
    void *parent_view = NULL;
    void *ro_view = NULL;
    unsigned char buf[4096];
    unsigned int init_value = 0x11223344u;
    unsigned int file_value = 0;
    DWORD bytes = 0;
    DWORD err = 0;
    DWORD code = 0;
    int access_violation = 0;

    ZeroMemory(&child, sizeof(child));
    if (!IPC_ASSERT_WIN32(ipc_create_temp_dir(dir, IPC_ARRAYSIZE(dir), L"ipc-lab-fmap"))) {
        return;
    }
    swprintf(file_path, IPC_ARRAYSIZE(file_path), L"%ls\\backing.bin", dir);
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabFileMap");
    swprintf(map_name, IPC_ARRAYSIZE(map_name), L"Local\\%ls", base);

    memset(buf, 0x11, sizeof(buf));
    memcpy(buf, &init_value, sizeof(init_value));
    hFile = CreateFileW(file_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (!IPC_ASSERT_WIN32(hFile != INVALID_HANDLE_VALUE)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_WIN32(WriteFile(hFile, buf, (DWORD)sizeof(buf), &bytes, NULL) &&
                          bytes == (DWORD)sizeof(buf))) {
        goto cleanup;
    }
    hMap = CreateFileMappingW(hFile, NULL, PAGE_READWRITE, 0, (DWORD)sizeof(buf), map_name);
    if (!IPC_ASSERT_WIN32(hMap != NULL)) {
        goto cleanup;
    }
    parent_view = MapViewOfFile(hMap, FILE_MAP_ALL_ACCESS, 0, 0, (SIZE_T)sizeof(buf));
    if (!IPC_ASSERT_WIN32(parent_view != NULL)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(((unsigned int *)parent_view)[0] == init_value,
                        "parent view initial value=0x%08lX", 
                        (unsigned long)((unsigned int *)parent_view)[0])) {
        goto cleanup;
    }

    swprintf(args, IPC_ARRAYSIZE(args), L"--child filemap_copy_child %ls", map_name);
    if (!IPC_ASSERT_MSG(ipc_child_spawn(NULL, args, NULL, 0, &child, &err),
                        "spawn filemap_copy_child failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(ipc_child_wait(&child, 5000, &code, &err),
                        "filemap_copy_child did not exit: err=%lu", (unsigned long)err)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(code == 0,
                        "filemap_copy_child failed: exit=%lu (10=open, 11=map, 12=initial, "
                        "13=private write not visible)", (unsigned long)code)) {
        goto cleanup;
    }
    if (!IPC_ASSERT_MSG(((unsigned int *)parent_view)[0] == init_value,
                        "parent view changed after child's private write: 0x%08lX",
                        (unsigned long)((unsigned int *)parent_view)[0])) {
        goto cleanup;
    }
    if (!IPC_ASSERT_WIN32(SetFilePointer(hFile, 0, NULL, FILE_BEGIN) != INVALID_SET_FILE_POINTER)) {
        goto cleanup;
    }
    ZeroMemory(buf, sizeof(buf));
    if (!IPC_ASSERT_WIN32(ReadFile(hFile, buf, (DWORD)sizeof(buf), &bytes, NULL) &&
                          bytes >= sizeof(file_value))) {
        goto cleanup;
    }
    memcpy(&file_value, buf, sizeof(file_value));
    IPC_ASSERT_MSG(file_value == init_value,
                   "file content changed after child's private write: 0x%08lX",
                   (unsigned long)file_value);

    /* Read-only view: reads work, writes raise an access violation. */
    hReadMap = OpenFileMappingW(FILE_MAP_READ, FALSE, map_name);
    if (IPC_ASSERT_WIN32(hReadMap != NULL)) {
        ro_view = MapViewOfFile(hReadMap, FILE_MAP_READ, 0, 0, (SIZE_T)sizeof(buf));
        if (IPC_ASSERT_WIN32(ro_view != NULL)) {
            IPC_ASSERT(((const unsigned int *)ro_view)[0] == init_value);
            __try {
                *(volatile unsigned char *)ro_view = 0x7F;
            } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION
                            ? EXCEPTION_EXECUTE_HANDLER
                            : EXCEPTION_CONTINUE_SEARCH) {
                access_violation = 1;
            }
            IPC_ASSERT_MSG(access_violation == 1,
                           "writing a PAGE_READONLY view should raise ACCESS_VIOLATION");
        }
    }

cleanup:
    if (ro_view != NULL) {
        UnmapViewOfFile(ro_view);
    }
    if (hReadMap != NULL) {
        CloseHandle(hReadMap);
    }
    if (parent_view != NULL) {
        UnmapViewOfFile(parent_view);
    }
    if (hMap != NULL) {
        CloseHandle(hMap);
    }
    if (hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(hFile);
    }
    ipc_child_close(&child);
    IPC_ASSERT(ipc_delete_tree(dir) == TRUE);
}

static void dacl_restricted_section(void)
{
    wchar_t sid[128];
    wchar_t sddl[256];
    wchar_t base[64];
    wchar_t name[160];
    wchar_t queried[1024];
    PSECURITY_DESCRIPTOR sd = NULL;
    SECURITY_ATTRIBUTES sa;
    ipc_section section;
    DWORD err = 0;
    HANDLE hOpen = NULL;

    ZeroMemory(&section, sizeof(section));
    ZeroMemory(&sa, sizeof(sa));

    if (!IPC_ASSERT_MSG(ipc_current_user_sid_string(sid, IPC_ARRAYSIZE(sid), &err),
                        "current user SID failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }
    if (!IPC_ASSERT_MSG(ipc_current_user_only_sddl(sddl, IPC_ARRAYSIZE(sddl), &err),
                        "build user-only SDDL failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }
    ipc_out("dacl: current user SID=%ls\n", sid);
    ipc_out("dacl: requested SDDL=%ls\n", sddl);
    if (!IPC_ASSERT_MSG(ipc_make_sd_from_sddl(sddl, &sd, &err),
                        "ConvertStringSecurityDescriptorToSecurityDescriptorW failed: %lu (%ls)",
                        (unsigned long)err, ipc_format_win32(err))) {
        return;
    }

    sa.nLength = (DWORD)sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    sa.bInheritHandle = FALSE;
    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabDaclShare");
    swprintf(name, IPC_ARRAYSIZE(name), L"Local\\%ls", base);

    if (IPC_ASSERT_MSG(ipc_section_create(name, 4096, &sa, &section, &err),
                       "CreateFileMappingW with user-only DACL failed: %lu (%ls)",
                       (unsigned long)err, ipc_format_win32(err))) {
        if (IPC_ASSERT_MSG(ipc_query_object_sddl(section.mapping, queried, IPC_ARRAYSIZE(queried), &err),
                           "query object SDDL failed: %lu (%ls)",
                           (unsigned long)err, ipc_format_win32(err))) {
            ipc_out("dacl: queried SDDL=%ls\n", queried);
            IPC_ASSERT_MSG(wcsstr(queried, sid) != NULL,
                           "queried DACL does not contain the current user SID");
            /* "WD" is the SDDL alias for Everyone (S-1-5-11); check the ACE form,
             * not a bare substring (generic rights contain "WD" as well). */
            IPC_ASSERT_MSG(wcsstr(queried, L"(A;;GA;;;WD)") == NULL &&
                               wcsstr(queried, L"(A;;CCDCLCSWRPSDRCWDWO;;;WD)") == NULL,
                           "queried DACL unexpectedly contains an Everyone (WD) ACE");
        }
        hOpen = OpenFileMappingW(FILE_MAP_READ, FALSE, name);
        IPC_ASSERT_MSG(hOpen != NULL, "same user should reopen the restricted section: err=%lu",
                       (unsigned long)GetLastError());
        if (hOpen != NULL) {
            CloseHandle(hOpen);
        }
        ipc_section_close(&section);
    }

    LocalFree(sd);
}

static void global_sync_objects_probe(void)
{
    wchar_t base[64];
    wchar_t name[192];
    HANDLE hEvt = NULL;
    HANDLE hMtx = NULL;
    HANDLE hSem = NULL;
    DWORD err = 0;
    BOOL all_ok = TRUE;

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabGlobal");

    swprintf(name, IPC_ARRAYSIZE(name), L"Global\\%lsEvt", base);
    hEvt = ipc_event_create(name, FALSE, FALSE, &err);
    if (hEvt == NULL) {
        ipc_out("probe: Global\\ Event failed: %lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        all_ok = FALSE;
    } else {
        ipc_out("probe: Global\\ Event created (non-elevated)\n");
        CloseHandle(hEvt);
    }

    swprintf(name, IPC_ARRAYSIZE(name), L"Global\\%lsMtx", base);
    hMtx = ipc_mutex_create(name, FALSE, &err);
    if (hMtx == NULL) {
        ipc_out("probe: Global\\ Mutex failed: %lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        all_ok = FALSE;
    } else {
        ipc_out("probe: Global\\ Mutex created (non-elevated)\n");
        CloseHandle(hMtx);
    }

    swprintf(name, IPC_ARRAYSIZE(name), L"Global\\%lsSem", base);
    hSem = ipc_semaphore_create(name, 0, 1, &err);
    if (hSem == NULL) {
        ipc_out("probe: Global\\ Semaphore failed: %lu (%ls)\n",
                (unsigned long)err, ipc_format_win32(err));
        all_ok = FALSE;
    } else {
        ipc_out("probe: Global\\ Semaphore created (non-elevated)\n");
        CloseHandle(hSem);
    }

    if (!all_ok) {
        IPC_SKIP("Global\\ Event/Mutex/Semaphore creation not permitted under this token");
    }
    IPC_ASSERT_MSG(all_ok == TRUE,
                   "Global\\ Event/Mutex/Semaphore should be creatable without elevation");
}

static void global_file_mapping_probe(void)
{
    wchar_t base[64];
    wchar_t name[192];
    HANDLE hMap;
    DWORD err = 0;
    ipc_token_info info;
    BOOL has_info;
    BOOL elevated;
    BOOL has_global_priv = FALSE;

    ipc_make_unique_name(base, IPC_ARRAYSIZE(base), L"IPCLabGlobalShare");
    swprintf(name, IPC_ARRAYSIZE(name), L"Global\\%ls", base);
    elevated = ipc_is_process_elevated();
    has_info = ipc_query_token_info(&info);
    if (has_info) {
        has_global_priv = info.has_create_global;
    }

    SetLastError(0);
    hMap = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, name);
    if (hMap != NULL) {
        ipc_out("probe: Global\\ file-mapping created (elevated=%d, SeCreateGlobalPrivilege=%d); "
                "closing and deleting\n",
                elevated ? 1 : 0, has_global_priv ? 1 : 0);
        CloseHandle(hMap);
        IPC_ASSERT(TRUE);
    } else {
        err = GetLastError();
        ipc_out("probe: Global\\ file-mapping failed: %lu (%ls) "
                "(elevated=%d, SeCreateGlobalPrivilege=%d)\n",
                (unsigned long)err, ipc_format_win32(err),
                elevated ? 1 : 0, has_global_priv ? 1 : 0);
        if (!elevated && !has_global_priv) {
            IPC_ASSERT_MSG(err == ERROR_ACCESS_DENIED,
                           "non-elevated Global\\ file-mapping expected ERROR_ACCESS_DENIED(5), got %lu",
                           (unsigned long)err);
        } else {
            IPC_ASSERT_MSG(FALSE,
                           "elevated/privileged token could not create Global\\ file-mapping: %lu (%ls)",
                           (unsigned long)err, ipc_format_win32(err));
        }
    }
}

static const ipc_test_case g_cases[] = {
    {"pagefile_section_cross_process", pagefile_section_cross_process},
    {"file_backed_mapping_view_protections", file_backed_mapping_view_protections},
    {"dacl_restricted_section", dacl_restricted_section},
    {"global_sync_objects_probe", global_sync_objects_probe},
    {"global_file_mapping_probe", global_file_mapping_probe},
};

int wmain(int argc, wchar_t **argv)
{
    if (argc >= 3 && wcscmp(argv[1], L"--child") == 0) {
        return child_main(argc, argv);
    }
    ipc_test_init("test_shared_memory", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

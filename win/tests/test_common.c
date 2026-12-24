#include "ipc_lab/test.h"
#include "ipc_lab/error.h"
#include "ipc_lab/elevation.h"

static void test_c17_standard(void)
{
    /* The project is compiled with /std:c17; MSVC reports 201710L for C17. */
    IPC_ASSERT_MSG(__STDC_VERSION__ == 201710L, "unexpected __STDC_VERSION__: %ld", (long)__STDC_VERSION__);

    /* Chinese string literals and wide strings compile under /utf-8. */
    IPC_ASSERT(strlen("中文测试") == 12); /* "中文测试" is 4 CJK chars = 12 UTF-8 bytes */
    IPC_ASSERT(wcslen(L"中文测试") == 4);
    IPC_ASSERT(sizeof(wchar_t) == 2);
}

static void test_utf_conversion(void)
{
    const wchar_t *src = L"跨进程 IPC 测试";
    char utf8[128];
    wchar_t back[128];
    char converted[128];

    ipc_utf16_to_utf8(src, utf8, sizeof(utf8));
    ipc_utf8_to_utf16(utf8, back, IPC_ARRAYSIZE(back));
    IPC_ASSERT(wcscmp(src, back) == 0);

    ipc_utf16_to_utf8(src, converted, sizeof(converted));
    IPC_ASSERT(strcmp(utf8, converted) == 0);
    IPC_ASSERT(strlen(utf8) > 0);
}

static void test_unique_names(void)
{
    wchar_t a[128];
    wchar_t b[128];

    ipc_make_unique_name(a, IPC_ARRAYSIZE(a), L"IPCLab");
    ipc_make_unique_name(b, IPC_ARRAYSIZE(b), L"IPCLab");
    IPC_ASSERT(a[0] != L'\0');
    IPC_ASSERT(wcsncmp(a, L"IPCLab_", 7) == 0);
    IPC_ASSERT(wcscmp(a, b) != 0);
}

static void test_guid_string(void)
{
    GUID g;
    wchar_t buf[64];

    IPC_ASSERT(ipc_new_guid(&g) == ERROR_SUCCESS);
    ipc_guid_to_string_w(&g, buf, IPC_ARRAYSIZE(buf));
    IPC_ASSERT(wcslen(buf) == 36);
    IPC_ASSERT(buf[8] == L'-' && buf[13] == L'-' && buf[18] == L'-' && buf[23] == L'-');
}

static void test_error_formatting(void)
{
    const wchar_t *w32 = ipc_format_win32(ERROR_ACCESS_DENIED);
    const wchar_t *wsa = ipc_format_wsa(10047);
    const wchar_t *hr = ipc_format_hresult(E_ACCESSDENIED);
    const wchar_t *rpc = ipc_format_rpc(1745);
    char utf8[256];

    IPC_ASSERT(w32 != NULL && w32[0] != L'\0');
    IPC_ASSERT(wsa != NULL && wsa[0] != L'\0');
    IPC_ASSERT(hr != NULL && wcsstr(hr, L"0x80070005") != NULL);
    IPC_ASSERT(rpc != NULL && rpc[0] != L'\0');
    ipc_utf16_to_utf8(w32, utf8, sizeof(utf8));
    IPC_ASSERT(strlen(utf8) > 0);
}

static void test_os_version_and_token(void)
{
    DWORD major = 0, minor = 0, build = 0;
    ipc_token_info info;

    IPC_ASSERT(ipc_get_os_version(&major, &minor, &build) == ERROR_SUCCESS);
    IPC_ASSERT(major >= 10);
    IPC_ASSERT(build > 0);

    IPC_ASSERT(ipc_query_token_info(&info) == TRUE);
    IPC_ASSERT(info.privilege_count > 0);
    ipc_token_info_print(&info);
}

static const ipc_test_case g_cases[] = {
    {"c17_standard", test_c17_standard},
    {"utf_conversion", test_utf_conversion},
    {"unique_names", test_unique_names},
    {"guid_string", test_guid_string},
    {"error_formatting", test_error_formatting},
    {"os_version_and_token", test_os_version_and_token},
};

int wmain(int argc, wchar_t **argv)
{
    ipc_test_init("test_common", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

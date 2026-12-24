#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/test.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

static void test_std_c17(void)
{
    ipc_test_begin("C17 standard");
#if defined(__STDC_VERSION__) && __STDC_VERSION__ == 201710L
    IPC_ASSERT(1);
    ipc_test_note("__STDC_VERSION__ = %ld", (long)__STDC_VERSION__);
#else
    IPC_ASSERT(0);
#endif
    IPC_ASSERT(sizeof(void *) == 8);
    (void)ipc_test_end();
}

static void test_unique_names(void)
{
    ipc_test_begin("unique names");
    char a[IPC_LAB_NAME_MAX];
    char b[IPC_LAB_NAME_MAX];
    ipc_lab_unique_name(a, sizeof(a), "t");
    ipc_lab_unique_name(b, sizeof(b), "t");
    IPC_ASSERT(strncmp(a, "ipc_lab_t_", 10) == 0);
    IPC_ASSERT(strlen(a) < 96);
    IPC_ASSERT(strcmp(a, b) != 0);
    ipc_test_note("example name: %s", a);
    (void)ipc_test_end();
}

static void test_errno_format(void)
{
    ipc_test_begin("errno format");
    const char *s = ipc_format_errno(EPERM);
    IPC_ASSERT(s != NULL && strstr(s, "Operation not permitted") != NULL);
    ipc_test_note("EPERM -> %s", s);
    (void)ipc_test_end();
}

static void test_temp_dir(void)
{
    ipc_test_begin("temp dir");
    char dir[64];
    IPC_ASSERT(ipc_lab_temp_dir(dir, sizeof(dir)) != NULL);
    IPC_ASSERT(strncmp(dir, "/tmp/ipc-lab-", 13) == 0);
    ipc_lab_cleanup_temp_dir(dir);
    (void)ipc_test_end();
}

int main(void)
{
    test_std_c17();
    test_unique_names();
    test_errno_format();
    test_temp_dir();
    return 0;
}

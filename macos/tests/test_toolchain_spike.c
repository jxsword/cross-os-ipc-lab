/*
 * S1 步骤1 toolchain / 基础能力 spike：
 *   - C17 标准与 UTF-8 字面量
 *   - 唯一名生成（pid + 单调时钟 + 序号）
 *   - 环境开关解析
 *   - errno 格式化（环形缓冲）
 *   - 自路径解析（_NSGetExecutablePath）
 *   - mkdtemp 临时目录创建/递归删除
 *   - posix_spawn 自身子进程：noop 退出码 / 指定退出码 / 超时 SIGKILL 清理
 * 子进程角色经 --child <role> 分派（对齐 M10 harness 设计）。
 */
#include "ipc_lab/common.h"
#include "ipc_lab/error.h"
#include "ipc_lab/harness.h"
#include "ipc_lab/test.h"

#include <string.h>

static void test_c17_standard(void)
{
    IPC_ASSERT_MSG(__STDC_VERSION__ == 201710L,
                   "unexpected __STDC_VERSION__: %ld", (long)__STDC_VERSION__);
    /* "中文测试" 为 4 个 CJK 字符 = 12 个 UTF-8 字节；macOS wchar_t 为 4 字节 UTF-32。 */
    IPC_ASSERT(strlen("中文测试") == 12);
    IPC_ASSERT(sizeof(wchar_t) == 4);
}

static void test_unique_names(void)
{
    char a[128];
    char b[128];

    ipc_make_unique_name(a, sizeof(a), "IPCLab");
    ipc_make_unique_name(b, sizeof(b), "IPCLab");
    IPC_ASSERT(a[0] != '\0');
    IPC_ASSERT(strncmp(a, "IPCLab_", 7) == 0);
    IPC_ASSERT(strcmp(a, b) != 0);
}

static void test_env_flag(void)
{
    IPC_ASSERT(ipc_env_flag("IPCLAB_DEFINITELY_NOT_SET_XYZ") == false);
}

static void test_errno_formatting(void)
{
    const char *s = ipc_format_errno(EACCES);

    IPC_ASSERT(s != NULL && s[0] != '\0');
    IPC_ASSERT(strstr(s, "13") != NULL);
    IPC_ASSERT(ipc_format_last_errno() != NULL);
}

static void test_self_path(void)
{
    char path[IPC_LAB_PATH_MAX];

    IPC_ASSERT(ipc_self_path(path, sizeof(path)) == 0);
    IPC_ASSERT(path[0] == '/');
    IPC_ASSERT(strstr(path, "toolchain") != NULL);
}

static void test_temp_dir(void)
{
    char dir[IPC_LAB_PATH_MAX];
    char probe[IPC_LAB_PATH_MAX + 32];
    FILE *f;

    IPC_ASSERT(ipc_create_temp_dir(dir, sizeof(dir), "Spike") == 0);
    IPC_ASSERT(strstr(dir, "Spike") != NULL);
    snprintf(probe, sizeof(probe), "%s/probe.txt", dir);
    f = fopen(probe, "w");
    IPC_ASSERT(f != NULL);
    if (f != NULL) {
        fputs("ok", f);
        fclose(f);
    }
    IPC_ASSERT(ipc_delete_tree(dir) == 0);
    IPC_ASSERT(access(dir, F_OK) != 0);
    /* 幂等：再次删除不存在的路径应返回 0。 */
    IPC_ASSERT(ipc_delete_tree(dir) == 0);
}

static void test_child_spawn_noop(void)
{
    char path[IPC_LAB_PATH_MAX];
    char *argv[4];
    ipc_child_process child;
    int code = -1;

    IPC_ASSERT(ipc_self_path(path, sizeof(path)) == 0);
    argv[0] = path;
    argv[1] = "--child";
    argv[2] = "noop";
    argv[3] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0,
                   "wait failed (errno %s)", ipc_format_last_errno());
    IPC_ASSERT_MSG(code == 0, "child exit=%d", code);
}

static void test_child_spawn_exit42(void)
{
    char path[IPC_LAB_PATH_MAX];
    char *argv[4];
    ipc_child_process child;
    int code = -1;

    IPC_ASSERT(ipc_self_path(path, sizeof(path)) == 0);
    argv[0] = path;
    argv[1] = "--child";
    argv[2] = "exit42";
    argv[3] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    IPC_ASSERT_MSG(ipc_child_wait(&child, 30000, &code) == 0,
                   "wait failed (errno %s)", ipc_format_last_errno());
    IPC_ASSERT_MSG(code == 42, "child exit=%d", code);
}

static void test_child_spawn_timeout(void)
{
    char path[IPC_LAB_PATH_MAX];
    char *argv[4];
    ipc_child_process child;
    int code = -1;
    int rc;

    IPC_ASSERT(ipc_self_path(path, sizeof(path)) == 0);
    argv[0] = path;
    argv[1] = "--child";
    argv[2] = "sleep5";
    argv[3] = NULL;
    IPC_ASSERT(ipc_child_spawn(NULL, argv, &child) == 0);
    /* 子进程睡 5s，等待窗口 300ms → 应超时并被 SIGKILL 清理（rc = -2）。 */
    rc = ipc_child_wait(&child, 300, &code);
    IPC_ASSERT_MSG(rc == -2, "expected timeout rc=-2, got %d (errno %s)",
                   rc, ipc_format_last_errno());
}

static const ipc_test_case g_cases[] = {
    {"c17_standard", test_c17_standard},
    {"unique_names", test_unique_names},
    {"env_flag", test_env_flag},
    {"errno_formatting", test_errno_formatting},
    {"self_path", test_self_path},
    {"temp_dir", test_temp_dir},
    {"child_spawn_noop", test_child_spawn_noop},
    {"child_spawn_exit42", test_child_spawn_exit42},
    {"child_spawn_timeout", test_child_spawn_timeout},
};

int main(int argc, char **argv)
{
    if (argc >= 3 && strcmp(argv[1], "--child") == 0) {
        const char *role = argv[2];

        if (strcmp(role, "noop") == 0) {
            return 0;
        }
        if (strcmp(role, "exit42") == 0) {
            return 42;
        }
        if (strcmp(role, "sleep5") == 0) {
            struct timespec ts = {5, 0};
            nanosleep(&ts, NULL);
            return 0;
        }
        return 99;
    }
    ipc_test_init("test_toolchain_spike", argc, argv);
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();
}

# macOS 分支上手指南（code-readme）

> 面向**初次接触本项目**的开发者：按本文顺序阅读（宏观 → 细节、静态阅读 → 动态调试），即可从零掌握源码与验证流程，不假设读者具备本项目背景。
> 配套文档：`README.md`（机制覆盖矩阵）、`ARCHITECTURE.md`（76 文件逐项注释树 + 架构分层）、`RESULTS.md`（全部 CI 实证结论）、`PLAN.md`（实施蓝图）。

## 1. 项目简介

**本项目是什么**：跨平台 IPC 实验仓库的 macOS 分支——用**纯 C17 + AppleClang + CMake** 把《macOS IPC 调研档》中全部可落地的 IPC 机制实现为**可运行、可验证**的最小封装，每个机制配套 ctest 用例，在 GitHub Actions（`macos-26` arm64 runner）上持续验证。仓库按三大系统分三个分支（`win` / `ubuntu` / `macos`），机制代码位于同名子目录 `macos/` 下。

**解决的问题**：调研文档的结论（"哪个 API 在 macOS 上可用/不可用、真实语义是什么"）不再停留于纸面——每条结论都由可复现的测试用例 + CI 运行日志实证固化（如：`MACH_SEND_Q_FULL` 在 SDK 26 头文件中不存在、满队列发送默认无限阻塞、`launchctl bootstrap` 的正确参数形态等，见 §8）。

**机制清单**（编号沿用调研档）：

| 编号 | 机制 | 一句话说明 |
|---|---|---|
| M01 | Mach port / mach_msg | macOS IPC 底座：内联/OOL 数据/OOL port、qlimit、超时、死名通知 |
| M02 | XPC C API + launchd | 系统推荐的高层 IPC：daemon 架构、fd 传递、endpoint、peer requirement |
| M03 | CFMessagePort | 具名消息端口（无需 launchd plist） |
| M04 | 分布式通知 | distnoted 广播（post/observe/注销） |
| M05–M08 | BSD 四件套 | pipe/FIFO、AF_UNIX（SCM_RIGHTS）、SysV SHM+XSI 信号量、POSIX shm+mmap |
| M09 | kqueue 统一事件面 | EVFILT_READ / MACHPORT（代收）/ PROC / USER |
| M10/M10b | 公共库 + 负向探针 | 测试框架、跨进程 harness；固化"不可用"结论的探针 |
| M11 | MIG | `.defs` → mig 生成桩 → client/server RPC |
| M12 | fileport | fd ↔ port 显式转换（SPI） |
| M13 | launchd 生命周期 | KeepAlive / ThrottleInterval / kickstart -k 重启 |
| M14/M15 | Apple Events / Pasteboard | AESendMessage 自发；Carbon 私有剪贴板 |
| M16 | 基准 + 探针 | mach_msg/pipe/uds/shm 往返时延与吞吐 |

**适用场景**：学习 macOS IPC 原理（每机制有最小可运行样例）；与 `win`、`ubuntu` 分支横向对比同机制的三大系统实现；把 `ipc_<module>` 静态库当作生产代码中调用这些 API 的最小参考封装。

## 2. 环境准备

| 组件 | 版本/要求 | 说明 |
|---|---|---|
| macOS | 26.x（CI 实测 26.7/Tahoe） | 部分 API（launchd gui 域、endpoint）依赖系统行为 |
| Xcode Command Line Tools | Xcode 26.x（AppleClang 21） | 提供 clang；CMake 闸门**强制 AppleClang**（非 AppleClang 直接 FATAL_ERROR）；S2 的 M11 还需要其中的 `mig` |
| CMake | ≥ 3.25 | CI 预装；缺失时 `brew install cmake` |
| git | 任意近期版本 | 分支/子目录模型见 §3 |
| 第三方库 | **无** | 合规脚本强制：仅 libc/pthread/`-framework` 系统框架 + 本地 `ipc_*` 静态库（见 §6.5） |

**构建选项**（全部可选，均有默认值）：

| 选项 | 值 | 作用 |
|---|---|---|
| `CMAKE_BUILD_TYPE` | `Debug` / `Release` | 标准 |
| `IPC_LAB_SANITIZE` | `address,undefined` | 开 ASan+UBSan；同时定义宏 `IPC_LAB_SANITIZE_ENABLED=1`（供测试按守卫 skip，见 §8） |
| `IPC_LAB_ENABLE_BENCH` | `ON`/`OFF`（presets 已含 ON） | 构建 M16 基准 `apps/ipc_bench` + 冒烟用例 `ipc_bench_smoke` |

presets：`clang-debug` / `clang-release`（binaryDir 固定 `macos/build`）。

**没有本地 Mac？** 本项目的验证完全走 CI：push 到 `macos` 分支 → GitHub Actions 双 job（Release + ASan/UBSan）自动构建并跑 21 项测试。注意触发策略：**纯文档提交（`macos/**.md`、`docs/**`）不触发 CI**；含代码的提交（含混合提交）必触发。

## 3. 快速上手

从克隆到第一次跑通（有本地 Mac；无 Mac 见上节 CI 路径）：

```bash
git clone git@github.com:jxsword/cross-os-ipc-lab.git
cd cross-os-ipc-lab
git switch macos                       # 机制代码在 macos 分支的 macos/ 子目录

# 一键路径（推荐）：Debug 构建 + 全量 ctest（含 bench 冒烟）
bash macos/scripts/run-all.sh
# 预期：=== Configure Debug === → === Build Debug === →
#       100% tests passed out of 21
#       run-all: done.
# 扩展：--release（追加 Release 轮）/ --sanitize（追加 ASan+UBSan 轮）/ --bench（跑基准）

# 三命令等价路径
cmake -S macos -B macos/build -DCMAKE_BUILD_TYPE=Release -DIPC_LAB_ENABLE_BENCH=ON
cmake --build macos/build --parallel
ctest --test-dir macos/build --output-on-failure --verbose
# 预期最后一行：100% tests passed out of 21
```

第一条可执行路径（跑统一演示）：

```bash
macos/build/apps/ipc_demo --list
# 预期输出：
# mechanisms: pipe fifo af_unix sysv_shm posix_shm mach kqueue
#   cf_message_port distributed_notification xpc fileport [mig] pasteboard apple_events

macos/build/apps/ipc_demo
# 预期输出（节选）：
# ==== macOS IPC lab demo ====
# [pipe] roundtrip 'demo-pipe' OK
# [mach] … / [xpc] …（部分机制在无图形会话时提示 SKIP）
# ==== demo done ====
```

## 4. 目录结构导览

三层心智模型，自底向上阅读：

1. **公共库 `ipc_common`**（`src/common/`）——所有代码的地基：输出、唯一名、测试框架、跨进程 harness；
2. **机制库 `ipc_<module>`**（`src/ipc/` + `src/advance/`）——每机制一个静态库，只封装不测试；
3. **测试与应用**（`tests/` + `apps/`）——注册表式用例 + 子进程角色分派；`ipc_demo`/`ipc_bench` 两个可执行。

**完整逐项注释树（76 个文件，每个文件一条注释）见 [ARCHITECTURE.md](ARCHITECTURE.md)**；本节不重复，只建立"目录 → 职责"的映射：`include/ipc_lab/`=每机制一头、`src/`=实现、`cmake/`=构建模块（含 AppleClang 闸门与 mig 集成）、`scripts/`=合规/探针/一键脚本、`tests/`=ctest 套件。

## 5. 核心模块解析

按**依赖与调用顺序**解析：先公共库（一切的地基），再机制库（按 BSD → Mach → CF → XPC → S2 advance 的复杂度递进），最后应用层。

### 5.1 公共库 `ipc_common`（`src/common/`）

| 文件 | 关键函数 | 输入 → 输出 | 设计意图 |
|---|---|---|---|
| `common.c` | `ipc_out(fmt, …)` | 格式串 → stdout（互斥串行化、行刷新） | 多线程/多进程日志不串行错乱 |
| | `ipc_make_unique_name(buf, cap, prefix)` | prefix → `prefix_<pid>_<单调ns>_<序号>` | 跨测试/跨进程命名空间防冲突（FIFO/shm/服务名通用） |
| | `ipc_write_full` / `ipc_read_full` | fd+缓冲 → 0/-1 | 处理 EINTR 与部分读写（信号打断/管道容量场景必用） |
| | `ipc_now_ms` | → 单调毫秒 | 所有超时的时钟基准（不受系统时间回拨影响） |
| `error.c` | `ipc_format_last_errno()` | errno → 文案（环形缓冲，线程安全） | 断言失败信息携带错误原因 |
| `test.c` | `ipc_test_init/run_cases/finish`、`IPC_ASSERT(cond)`、`IPC_ASSERT_MSG(cond, …)`、`IPC_SKIP(reason)` | — | **测试框架核心**：断言失败记 `[FAIL] <文件:行>`；skip 计数到用例级；`finish` 在全 skip 套件返回 77（ctest SKIP）、混合套件返回 0（部分实跑也算过）——此语义由 test_xpc_service 教训引入 |
| `harness.c` | `ipc_child_spawn(exe, argv, &child)` | argv（含 `--child <role>`）→ 子进程（独立进程组） | 跨进程测试统一骨架：posix_spawn 拉起**自身**并按角色分派 |
| | `ipc_child_wait(&child, timeout, &code)` | → 0/-1/-2 | 超时先 SIGTERM 后 `killpg` SIGKILL，杜绝挂死测试 |
| | `ipc_create_temp_dir` / `ipc_delete_tree` | → 唯一目录 | mkdtemp + nftw 递归清理 |
| | `ipc_self_path(buf, cap)` | → 可执行绝对路径 | launchd plist 的 ProgramArguments / spawn 自身必需 |

### 5.2 机制库 `ipc_<module>`（只封装、不测试；PUBLIC 链接 ipc_common）

| 库 | 机制 | 关键 API | 陷阱与设计意图（CI 实证） |
|---|---|---|---|
| `ipc_pipe_fifo` | M05 | `ipc_pipe_create`、`ipc_fd_set_nonblocking`、`ipc_fifo_create/open_writer/open_reader` | SIGPIPE 默认处置会杀进程（退出码 141）——测试断言双路径 |
| `ipc_af_unix` | M06 | stream/DGRAM 连接、SCM_RIGHTS 传 fd、对端身份 | 身份用 `LOCAL_PEERPID`+`LOCAL_PEERCRED`（**无** `LOCAL_PEEREID`/`SO_PEERCRED`） |
| `ipc_sysv_shm` | M07 | `shmget/shmat` + XSI 信号量 | shmid/semid 经 argv 传子进程 |
| `ipc_posix_shm` | M08 | `shm_open/ftruncate/mmap` + named sem | `sem_*` 已 deprecated——pragma 集中封装；`st_size` 可能按页取整（断言放宽 ≥） |
| `ipc_mach_port` | M01 | `ipc_mach_port_create_pair/set_qlimit`、`ipc_mach_send_simple/recv_simple`、OOL 数据/port 收发、死名通知 | `msgh_size` 必须 **8 字节对齐**且只含头+payload（否则 `MACH_RCV_TOO_LARGE`）；满队列 NONE-timeout **无限阻塞**；死名通知实为 PORT_DELETED/DESTROYED/DEAD_NAME 家族 |
| `ipc_kqueue` | M09 | `ipc_kq_add_*` / `ipc_kq_wait_event` | `EVFILT_MACHPORT` 必须注册即给 `MACH_RCV_MSG`+`ext[0]/ext[1]`（内核代收）；`EVFILT_USER` 输出 fflags 为存储值 |
| `ipc_cf_message_port` | M03 | create local/remote、reply、invalidation | 回调 context 必须 `CFMessagePortContext.info` 包装 |
| `ipc_cf_notify` | M04 | post/observe/remove | distnoted 广播为尽力而为 |
| `ipc_xpc_service` | M02/M13 | `ipc_xpc_create_listener/client`、`ipc_xpc_send_with_reply`、plist 写入器（helper_arg0..4）、`bootstrap_gui(带 errbuf)`/`bootout`/`kickstart_kill`/`print_pid` | **daemon 架构**：plist 拉起的 helper 当服务 listener；reply 正道=`xpc_dictionary_create_reply(原始请求)`；详见 §8 |
| `ipc_mig` | M11 | mig 生成的 client stub + `mach_msg_server(ipc_lab_mig_server, …)` | demux 名为 `<subsystem>_server`（不带前缀）；例程首参必须 mach_port_t |
| `ipc_fileport` | M12 | `ipc_fileport_makeport/makefd` | 非法 fd 返回 EINVAL（非 EBADF）；`__has_include` 守卫 ENOSYS 存根 |
| `ipc_apple_events` | M14 | `ipc_ae_send_self_nowait` | headless 行为非确定（守卫覆盖） |
| `ipc_pasteboard` | M15 | `ipc_pb_create_unique/write_text/read_text` | `kPasteboardUnique` SDK 26 不再导出（本地 CFSTR 兜底） |

### 5.3 应用层（`apps/`）

- **`ipc_demo`**：`--list` 打印机制清单；无参按 g_demos 顺序串跑（pipe → fifo → uds → sysv_shm → posix_shm → mach → kqueue → cf_message_port → distributed_notification → xpc → fileport → [mig] → pasteboard → apple_events）；`--child` 两个角色：`demo_fifo_writer`（向 FIFO 写 `"demo-fifo!"`）、`demo_notify_poster`（post 分布式通知）。
- **`ipc_bench`**：`--quick`（200 迭代，CI 冒烟）/ `--iters N`（默认 2000）；四链路各输出一行 `[BENCH] <name> iters=N total=T ms avg=… us/op … ops/s`（name ∈ mach_msg/pipe/uds/shm+sem）。

## 6. 调试与分析指南

### 6.1 运行单个测试

```bash
# 按名字正则（-V 展开每用例输出）
ctest --test-dir macos/build -R '^test_mach_port$' -V
# 直接跑测试二进制（等价于 ctest 里那一跳）
macos/build/test_mach_port
# 按标签过滤（labels 见下表）
ctest --test-dir macos/build -L mach -V          # M01 相关
ctest --test-dir macos/build -L launchd -V       # M13
```

标签全集：`unit`（spike/common/probes/check_pure_c/probe_sdk_apis）、`bsd`（pipe/af_unix/sysv/posix）、`mach`（mach_port/mach_port_cross）、`kqueue`、`cf`（cf_message_port/cf_notify）、`xpc`（xpc_service；`launchd` 另有细分）、`advance`（mig/fileport/apple-events/pasteboard，另有 `mig`/`fileport` 细分）、`bench`（ipc_bench_smoke）。

### 6.2 日志语法（读懂 ctest 输出）

| 前缀 | 含义 |
|---|---|
| `[CASE] <名>` | 用例开始 |
| `[PASS] / [FAIL] <名>` | 用例结束状态；`[FAIL]` 上方必有带**文件:行号**的断言详情 |
| `[SKIP] <名>` | 用例触发守卫跳过；**原因紧跟其后**（CI 需 `--verbose` 才可见） |
| `[SUMMARY] …` | 套件收尾：cases/checks/passed/failed/skipped/**skip_cases**（全 skip 套件 exit 77 → ctest 标 Skipped；混合套件 exit 0） |
| `[DAEMON-LOG] / [M13-LOG]` | launchd daemon 里程碑文件日志被测试**回读**（daemon 的 stdout 在 launchd 下不可见，文件是唯一观测面） |
| `[XPC] reply desc=…` | XPC reply 诊断（`xpc_copy_description` 全量键值） |
| `[PROBE]` | 能力探针输出（负向结论的证据行） |
| `[BENCH]` | 基准行（字段见 §7 示例 D） |

### 6.3 sanitizer 构建

```bash
bash macos/scripts/run-all.sh --sanitize    # 或手动：
cmake -S macos -B macos/build-sanitize -DCMAKE_BUILD_TYPE=Debug \
  -DIPC_LAB_SANITIZE=address,undefined -DIPC_LAB_ENABLE_BENCH=ON
cmake --build macos/build-sanitize -j && ctest --test-dir macos/build-sanitize -V
```

UBSan 违规会直接 `runtime error:` 落日志并计失败；ASan 报告带符号栈。注意守卫 skip 通道：构建定义 `IPC_LAB_SANITIZE_ENABLED=1`，个别测试（如 test_mig）据此 skip——原因是 ASan 与被测机制存在已知交互（见 §8），机制语义在 Release job 全量验证。

### 6.4 launchd / daemon 专项排查

- **daemon 里程碑文件日志**：daemon（launchd 拉起的 helper）的 stdout 不可见，其关键阶段（spawned → listener-ok → peer-accepted → hello-received → ack-sent → …）写入 plist 第 5 参指定的日志文件；测试失败时自动回读为 `[DAEMON-LOG]` 行。
- **bootstrap 失败原因**：`ipc_xpc_launchctl_bootstrap_gui` 的 errbuf 捕获 launchctl 的 stdout+stderr，随 `[SKIP]` 一起落日志（如 `Unrecognized target specifier`）。
- **daemon 存活判定**：`launchctl print gui/<uid>/<label>` 解析 pid（`ipc_xpc_launchctl_print_pid`）；daemon 捕获 SIGTERM 并写日志（区分主动 bootout 与异常死亡）。

### 6.5 静态检查（无需运行即可发现问题）

- `check_pure_c`（6 项）：无 C++ 源/头；CMake 仅启用 C；C17 + `_DARWIN_C_SOURCE` + AppleClang 闸门；链接白名单（libc/pthread/`-framework` 系统框架/`ipc_*`）；无第三方库与绝对路径引用；无 C++ 运行时链接。
- `probe_sdk_apis`：SDK 头文件能力探针（XPC requirement API 版本、`MACH_SEND_Q_FULL` 存在性、`mqueue.h`/`LOCAL_PEERCRED` 等），markdown 表落 CI 日志。

### 6.6 CI 排查

- push 后到 Actions 页看 `macos-ipc` workflow；双 job（build-test/sanitizer）独立 VM。
- 失败分析：`gh run view <id> --log-failed`（或网页）→ 先看 `[FAIL]` 的文件:行号回源码，再看 `[SKIP]` 是否把关键用例跳掉了。
- runner 容量不足时 job 约 15 分钟被取消（标注 capacity constraints）——**原样 rerun 即可**，代码无需改动。
- 纯文档推送（`macos/**.md`、`docs/**`）不触发 CI（by design，省排队时间）。

## 7. 使用示例

### 示例 A：写一个最小 ctest 用例（从零到绿）

```c
/* tests/test_pipe_fifo.c 内新增（或参照新建独立套件） */
static void test_pipe_basic_rw(void)
{
    int fds[2] = {-1, -1};
    const char msg[] = "pipe-payload-跨进程-中文";
    char buf[128];

    IPC_ASSERT(ipc_pipe_create(fds) == 0);                      /* 1. 断言失败即记 [FAIL]，用例继续（可 goto cleanup） */
    IPC_ASSERT(ipc_write_full(fds[1], msg, sizeof(msg)) == 0);  /* 2. 全量写（处理 EINTR/部分写） */
    IPC_ASSERT(ipc_read_full(fds[0], buf, sizeof(msg)) == 0);   /* 3. 恰好读满 */
    IPC_ASSERT(memcmp(buf, msg, sizeof(msg)) == 0);             /* 4. 内容一致 */
    close(fds[0]);                                              /* 5. 资源清理（失败路径也需保证） */
    close(fds[1]);
}

/* 注册到用例表（框架按顺序执行并统计） */
static const ipc_test_case g_cases[] = {
    {"pipe_basic_rw", test_pipe_basic_rw},
    /* … */
};

int main(int argc, char **argv)
{
    ipc_test_init("test_pipe_fifo", argc, argv);                /* 套件名进 [SUMMARY] */
    ipc_test_run_cases(g_cases, IPC_ARRAYSIZE(g_cases));
    return ipc_test_finish();                                   /* 全 skip→77；有失败→1；否则 0 */
}
```

要点：`IPC_ASSERT` 失败**不中止**用例（继续执行便于收集多个失败）；需要提前退出时 `IPC_SKIP` / `goto cleanup`。新建独立套件 = 新 `tests/test_xxx.c`（同 main 三件套）+ `cmake/` 挂 `ipc_lab_add_test`（一行完成 SKIP_RETURN_CODE/TIMEOUT/链接）。

### 示例 B：FIFO 跨进程通信（公共库 + harness）

```c
/* 在 apps/ipc_demo.c 内（复用其 --child demo_fifo_writer 写端角色） */
static void my_fifo_roundtrip(void)
{
    char dir[IPC_LAB_PATH_MAX], path[IPC_LAB_PATH_MAX * 2];
    char self[IPC_LAB_PATH_MAX], buf[16];
    char *argv[5];
    ipc_child_process child;
    int rfd, code = -1;

    ipc_create_temp_dir(dir, sizeof(dir), "MyFifo");          /* 1. 唯一临时目录（防并发冲突） */
    snprintf(path, sizeof(path), "%s/my.fifo", dir);
    ipc_fifo_create(path);                                    /* 2. mkfifo(0600) */
    ipc_self_path(self, sizeof(self));                        /* 3. 自路径：spawn 自身必需 */
    argv[0] = self; argv[1] = "--child"; argv[2] = "demo_fifo_writer";
    argv[3] = path; argv[4] = NULL;                           /* 4. 角色名 + FIFO 路径传子进程 */
    ipc_child_spawn(NULL, argv, &child);                      /* 5. 子进程独立进程组（便于超时清理） */
    rfd = ipc_fifo_open_reader(path, false);                  /* 6. 阻塞至写端打开 */
    ipc_read_full(rfd, buf, 10);                              /* 7. 读 "demo-fifo!" */
    ipc_child_wait(&child, 30000, &code);                     /* 8. 回收（超时 TERM→KILL） */
    ipc_out("fifo got: %.10s\n", buf);                        /* 9. 预期 fifo got: demo-fifo! */
    close(rfd);
    ipc_delete_tree(dir);                                     /* 10. 幂等清理 */
}
```

逐步作用见行尾注释；完整可运行版本即 `ipc_demo` 的 `demo_fifo`。独立程序使用时需自行实现写端角色（参考 `demo_fifo_writer`：`ipc_fifo_open_writer` + `ipc_write_full`）。

### 示例 C：XPC client 调用（daemon 架构下的客户端侧）

```c
/* 前置：服务已由 launchctl bootstrap gui/<uid> 注册（plist 由
 * ipc_xpc_write_launchd_plist 生成，daemon 为 plist 拉起的 listener——
 * 完整架构见 tests/test_xpc_service.c 的 daemon 模式） */
xpc_connection_t conn = ipc_xpc_create_client("IPCLab.MyService");

/* handler 类型为 block（XPC C API 强制，本项目唯一 Clang C 扩展例外）；
 * 失效/错误以 XPCError 字典在此送达 */
xpc_connection_set_event_handler(conn, ^(xpc_object_t ev) { /* 处理或忽略 */ });
xpc_connection_resume(conn);

xpc_object_t msg = xpc_dictionary_create(NULL, NULL, 0);
xpc_dictionary_set_string(msg, "kind", "hello");
xpc_object_t reply = NULL;
/* 同步等 reply（daemon 侧经 xpc_dictionary_create_reply(原始请求) 回发） */
if (ipc_xpc_send_with_reply(conn, msg, &reply, 10000) == 0) {
    /* reply 中取 "kind" 等字段 */
}
xpc_release(msg);
xpc_connection_cancel(conn);
xpc_release(conn);
```

### 示例 D：跑基准并解读

```bash
macos/build/apps/ipc_bench --quick
# [BENCH] ipc_bench start: iters=200
# [BENCH] mach_msg   iters=200 total=2 ms avg=  10.00 us/op     100000 ops/s
# [BENCH] pipe       iters=200 total=1 ms avg=   5.00 us/op     200000 ops/s
# …（uds / shm+sem 同型）
# [BENCH] ipc_bench done
```

`avg` 为单次完整往返均值；`ops/s = iters × 1000 / total_ms`。四链路含义：mach_msg（port pair 双向）、pipe（双管道）、uds（socketpair）、shm+sem（匿名共享内存 + 双 named sem 握手，含调度切换）。

## 8. 常见问题与排查

现象 → 原因 → 解决（全部为本项目 CI 实证；出处见 RESULTS.md）。

**构建期**

| 现象 | 原因 | 解决 |
|---|---|---|
| `FATAL_ERROR`：非 AppleClang | 编译器闸门强制 | 在 macOS 上用 Xcode CLT 的 clang |
| CMake 配置直接报版本错误 | CMake < 3.25 | `brew install cmake` |
| `ipc_mig`/`test_mig` 目标缺失 | `mig` 未找到（CLT 不全） | 装 Xcode CLT；M11 自动跳过其余不受影响 |

**Mach 语义类（测试/自研代码通用）**

| 现象 | 原因 | 解决 |
|---|---|---|
| 发送返回 `MACH_SEND_INVALID_HEADER` | `msgh_size` 非 8 字节对齐 | 尺寸向上对齐到 8 字节 |
| 接收返回 `MACH_RCV_TOO_LARGE` | 线上消息含尾部 padding，msg+trailer > 接收缓冲 | 线上只发"头+实际 payload" |
| 满队列发送**卡死** | `MACH_MSG_TIMEOUT_NONE` 满队列默认无限阻塞；`MACH_SEND_Q_FULL` 在 SDK 26 未定义 | 发送一律带超时，按 `MACH_SEND_TIMED_OUT` 处理 |
| 死名通知收不到 | 只等 `MACH_NOTIFY_DEAD_NAME` | port 销毁实际送达家族：PORT_DELETED/PORT_DESTROYED/DEAD_NAME（id 0x41 实证） |
| 对端身份取不到 | 误用 `LOCAL_PEEREID`/`SO_PEERCRED` | 用 `LOCAL_PEERPID` + `LOCAL_PEERCRED` |

**XPC / launchd 类**

| 现象 | 原因 | 解决 |
|---|---|---|
| `Unrecognized target specifier` | `launchctl bootstrap gui <uid> …` 拆开传参 | 域为单参数 `gui/<uid>` |
| helper 立即退出（码 99） | plist ProgramArguments 缺服务名（`argv[3]==NULL`） | plist 写入器传入服务名（helper_arg3/4） |
| reply kind=(null) / 连接中断 | 回发普通 dict 不构成 reply；peer 连接未 retain；daemon 未就绪 | 用 `xpc_dictionary_create_reply(原始请求)`；listener 事件对象 retain；client 做 roundtrip 预热重试 |
| 从 fd 对象取 fd 报未声明 `xpc_fd` | SDK 无该 getter | 用 `xpc_fd_dup`（dup 语义，调用方 close） |
| peer requirement 连接被拒 | requirement 与 ad-hoc 身份不匹配 | API 可调用已验证；按 PLAN §12 降级 skip |
| `bootstrap_register` kr=112 | BOOTSTRAP_NOT_PRIVILEGED | 该路已不可行；跨进程传 right 走 launchd/XPC（M02 实证） |

**S2 其他**

| 现象 | 原因 | 解决 |
|---|---|---|
| sanitizer job 下 test_mig 挂死 | ASan 与 mig stub 合并 SEND+RCV `mach_msg` 死锁 | 守卫 skip（`IPC_LAB_SANITIZE_ENABLED`）；语义在 Release 验证 |
| 编译错：`kPasteboardUnique` 未声明 | SDK 26 不再导出 | 本地 `CFSTR("Apple CFPasteboard unique")` 兜底 |
| Apple Events 忽而过/忽 skip | headless 环境行为非确定 | 守卫覆盖，以成功轮为实证 |
| shm `st_size` 断言失败 | 页取整 | 断言放宽为 `>=` 申请值 |
| `sem_init` ENOSYS / 无 `<mqueue.h>` | macOS 未实现 | 用 named sem（`sem_open`，deprecated 集中封装）/ 换机制 |

**框架与 CI**

| 现象 | 原因 | 解决 |
|---|---|---|
| 套件全 skip 却标 Passed | skip 用例中先做的检查让 passes>0 | 已修：用例级 skip 计数，全 skip 套件返回 77 |
| `[SKIP]` 原因在 CI 里看不到 | `--output-on-failure` 不显示通过用例输出 | CI 已加 `--verbose`；本地用 `-V` |
| job 约 15 分钟被取消（capacity） | macos-26 runner 容量不足 | 原样 rerun（代码无需改） |
| 文档提交触发/不触发 CI | paths 过滤：`macos/**` 正向 + `!macos/**.md` 排除 | 纯文档不触发；混合提交必触发 |

## 附录 A：平台结论速查表（全部 CI 实证）

| 结论 | 位置 |
|---|---|
| 无 `LOCAL_PEEREID`/`unpcbid` | af_unix_ipc.c、RESULTS.md |
| 满队列 NONE-timeout 无限阻塞 | mach_port.c 注释 |
| `MACH_SEND_Q_FULL` SDK 未定义 | probes.c、RESULTS.md |
| msgh_size 需 8 字节对齐 | mach_port.c |
| MACHPORT 代收需 ext[0]/ext[1]+MACH_RCV_MSG | kqueue_ipc.c |
| XPC handler 为 block；listener 收连接非消息 | xpc_service.c 注释 |
| CFMessagePort context 需包装 | cf_message_port.c |
| MIG demux 名为 `<subsystem>_server`；例程首参必须 mach_port_t | advance.cmake、ipc_mig.defs 注释 |
| ASan × mig 合并 send+rcv stub 死锁（守卫 skip） | test_mig.c、CMakeLists |
| fileport 非法 fd 返回 EINVAL | fileport.c |
| `kPasteboardUnique` SDK 26 不再导出 | pasteboard.c |
| `launchctl bootstrap` 域须单参数 `gui/<uid>` | xpc_service.c |
| plist ProgramArguments 须传服务名 | xpc_service.c、test_xpc_service.c |
| XPC reply 正道=`xpc_dictionary_create_reply(原始请求)` | test_xpc_service.c |
| listener 收到的 peer 连接跨 handler 使用必须 retain | test_xpc_service.c |
| launchd 按需拉起竞态以 roundtrip 探活重试吸收 | test_xpc_service.c |
| `bootstrap_register` 注册 task right 被拒（kr=112）恒 skip | test_mach_port_cross.c、RESULTS.md |
| fd 从 XPC fd 对象提取用 `xpc_fd_dup`（dup 语义，调用方 close；无 xpc_fd getter） | test_xpc_service.c |
| 测试进程不能抢当 launchd 服务 listener（daemon 架构） | test_xpc_service.c 头注释 |

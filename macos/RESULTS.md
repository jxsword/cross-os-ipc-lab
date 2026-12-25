# RESULTS — macOS 分支验证结果

环境：GitHub Actions `macos-26`（arm64，macOS 26.x Tahoe），Apple clang 21.x，CMake（CI 预装）。
判据：每个 S1 步骤 push → Release + ASan/UBSan 双 job 全绿（ctest）。

## 步骤验收

| 步骤 | 内容 | 结果 |
|---|---|---|
| 1 | 骨架（CI/CMake/框架/harness/spike） | ✅ 8/8 → 15/15 用例全绿 |
| 2 | BSD 批量（M05–M08） | ✅ 5/5 → 12/12 全绿 |
| 3 | Mach/kqueue（M01/M09/M10b） | ✅ 8/8 全绿 |
| 4 | CF/XPC（M03/M04/M02/M01 跨进程） | ✅ 12/12 全绿（XPC launchd 真实通过，未 skip） |
| 5 | 合规与探针（check_pure_c/probe/test_common） | ✅ 15/15 全绿 |

最终：ctest 15/15（Release 与 ASan+UBSan 双 job），`check_pure_c` 通过，`ipc_demo` 串跑全部已实现机制。

## SDK 探针留档（probe_sdk_apis / test_probes CI 实证）

| 探针 | 结果 | 备注 |
|---|---|---|
| `<mqueue.h>` | 不存在 ✓ | macOS 从未实现 POSIX 消息队列（调研档 #1） |
| `sem_init` | ENOSYS ✓ | 仅 `sem_open`（deprecated，M08 集中封装） |
| `SO_PEERCRED` | 未定义 ✓ | macOS 用 `LOCAL_PEERCRED`+`LOCAL_PEERPID` |
| `LOCAL_PEEREID`/`struct unpcbid` | 不存在 ✓ | FreeBSD 专属（调研档 #2 实证） |
| `MACH_SEND_Q_FULL` | SDK 头**未定义** | 满队列 NONE-timeout 默认无限阻塞（调研档 #13 定夺） |
| `MACH_SEND_WOULD_BLOCK` | SDK 头未定义 | 同上 |
| `xpc_connection_set_peer_code_signing_requirement` | `API_AVAILABLE(macos(12.0))` | 与 PLAN §2 预期一致 |
| `xpc_connection_get_audit_token` | SDK public 头声明 | xpc/connection.h |
| `bootstrap_register` | 可用（deprecated） | M01 跨进程 send-right 换位用例通过 |

## 平台行为实证（测试驱动）

- SIGPIPE 默认处置：子进程被终止，退出码 141 = 128+13（M05）。
- fork 不继承任意 Mach port right（跨进程传 right 走 bootstrap/XPC，PLAN §2.3 结论）。
- CFMessagePort 具名注册无需 launchd plist（macOS，PLAN §2.4 结论）。
- launchd gui 域在 headless runner 可用（`launchctl bootstrap gui/$(id -u)`，M02 通过）。
- `shm_open` 对象 `st_size` 可能按页取整（断言放宽为 ≥ 申请值）。

## 遗留（待用户批复）

- `docs/macOS-IPC机制调研.md` §3 问题清单（13 条）未经逐条批复未修改；本文件与代码注释中的实证（LOCAL_PEEREID 缺失、MACH_SEND_Q_FULL 未定义、满队列阻塞语义等）可直接作为批复依据。
- S2（M11–M16）待放行。

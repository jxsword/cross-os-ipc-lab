# RESULTS — macOS 分支验证结果

环境：GitHub Actions `macos-26`（arm64，macOS 26.x Tahoe），Apple clang 21.x，CMake（CI 预装）。
判据：每个步骤 push → Release + ASan/UBSan 双 job 全绿（ctest）。

## 步骤验收

| 步骤 | 内容 | 结果 |
|---|---|---|
| 1 | 骨架（CI/CMake/框架/harness/spike） | ✅ 8/8 → 15/15 用例全绿 |
| 2 | BSD 批量（M05–M08） | ✅ 5/5 → 12/12 全绿 |
| 3 | Mach/kqueue（M01/M09/M10b） | ✅ 8/8 全绿 |
| 4 | CF/XPC（M03/M04/M02/M01 跨进程） | ✅ 12/12 全绿（后续补全：bootstrap 语法修正后 launchd 用例真实通过，见「launchd 探因」） |
| 5 | 合规与探针（check_pure_c/probe/test_common） | ✅ 15/15 全绿 |
| S2-8a | M11 MIG + M12 fileport | ✅ M11 Release job 真实通过（sanitizer 守卫 skip=77，见实证）；M12 绿 |
| S2-8b | M13 launchd KeepAlive/kickstart -k | ✅ **真实通过**（KeepAlive 拉起、kickstart -k 重启 pid 变化、print pid 解析，最终 run 双 job 绿） |
| S2-8c | M14 Apple Events + M15 Pasteboard | ✅ M15 绿；M14 一轮通过一轮 skip（守卫覆盖，headless 行为非确定） |
| S2-8d | M16 基准 + 探针扩展 | ✅ bench 冒烟双 job 绿 + 探针扩展 |

最终代码验证（run 51957847030，其后纯文档轮 51949438973 亦绿）：ctest 21 项，Release **21/21 全通过**，ASan+UBSan 全绿（test_mig 按守卫 skip=77）；`check_pure_c` 通过，`ipc_demo` 串跑全部已实现机制。

## S2 实证（CI 驱动）

- **MIG（SDK 26 新式产物）**：
  - demux 函数仍生成，名为 `<subsystem>_server`（`boolean_t ipc_lab_mig_server(mach_msg_header_t*, mach_msg_header_t*)`），**不带 ServerPrefix**（前缀仅作用于例程名 `ipc_mig_srv_*`）；
  - subsystem 结构（`const struct <prefix><subsystem>_subsystem`）首字段即 `mig_server_routine_t server`，另含 `start/end/maxsize/reserved/routine[N]`（`struct routine_descriptor`，其 `stub_routine` 为 void 返回）；
  - `.defs` 例程**首参必须是 mach_port_t**（"Routine ping doesn't have a server port argument" 实证）；ServerPrefix/UserPrefix 分离 client/server 同名例程符号；
  - `type T = array[] of int` 生成代码引用 `T` 但不产出 C typedef，需自行提供头（本项目改用内建 int 例程规避，数组版留档）；
  - **ASan 交互**：mig client stub 的合并 SEND+RCV `mach_msg` 在 ASan 拦截下死锁（挂点实证 run 51902661594）→ sanitizer job 按 `IPC_LAB_SANITIZE_ENABLED` 守卫 skip（exit 77）；RPC 往返/多例程/失效目标语义在 Release job 全量验证。
- **fileport（SPI）**：`fileport_makeport/makefd` 实测可用（fd→port→fd 往返、跨线程经 mach_msg 传 right 后还原 fd 写读一致）；`fileport_makeport(-1)` 返回 **EINVAL**（非 POSIX EBADF 惯例）。
- **launchd 生命周期（M13）**：`KeepAlive`+`ThrottleInterval` plist 真实拉起常驻服务；`launchctl kickstart -k` 杀旧起新（pid 变化 + 重连 roundtrip）；`launchctl print` pid 解析——**最终 run 真实通过**。
- **launchd 探因（重要更正与修复链）**：此前「XPC launchd/M13 真实通过」表述有误——套件绿掩盖守卫 skip（`--output-on-failure` 不显示通过用例输出）。加 `--verbose` + stderr 捕获后探得三个叠加根因并全部修复：① `launchctl bootstrap` 域参数须单参数 `gui/<uid>`（拆开报 Unrecognized target specifier）；② plist ProgramArguments 须传服务名（缺则 helper argv[3]==NULL 退出 99）；③ XPC reply 须经 `xpc_dictionary_create_reply(原始请求)` 构造并回发（普通 dict 回发不构成 reply 且伴随 Connection interrupted）；④ listener 收到的 peer 连接事件对象跨 handler 使用必须 retain；⑤ launchd 按需拉起有竞态窗口，client 以 roundtrip 探活重试吸收。peer requirement：requirement 拒绝连接时按 PLAN §12 降级 skip（API 可调用已验证）。
- **Apple Events（M14）**：`AESendMessage` 自发（kCurrentProcess, kAENoReply）在 headless runner **真实成功**（无 TCC 阻断）。
- **Pasteboard（M15）**：`PasteboardCreate(kPasteboardUnique)` 私有剪贴板写读真实可用；**SDK 26 头文件不再导出 `kPasteboardUnique` 常量** → 按 Apple 历史文档值本地 `CFSTR("Apple CFPasteboard unique")` 兜底。
- **M16 探针扩展**：`bootstrap_register` 声明仍在（servers/bootstrap.h，deprecated；行为探针口径已对齐测试——注册 task send right，预期/实测 kr=112）；`sys/fileport.h` 存在。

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
| `bootstrap_register` | 声明在（deprecated）；运行时**拒绝**（kr=112=BOOTSTRAP_NOT_PRIVILEGED，注册 task send right 实证；探针注册 host port 则 0x0） | M01 跨进程换位用例恒 skip |

## 平台行为实证（测试驱动）

- SIGPIPE 默认处置：子进程被终止，退出码 141 = 128+13（M05）。
- fork 不继承任意 Mach port right（跨进程传 right 走 bootstrap/XPC，PLAN §2.3 结论）。
- CFMessagePort 具名注册无需 launchd plist（macOS，PLAN §2.4 结论）。
- launchd gui 域在 headless runner 可用（`launchctl bootstrap gui/$(id -u)`，M02 通过）。
- `shm_open` 对象 `st_size` 可能按页取整（断言放宽为 ≥ 申请值）。

## 记录性偏差（对 PLAN.md）

- CI 触发策略（2026-12-26，PLAN §8 已同步）：`push`/`pull_request` 的 paths 过滤排除 `macos/**.md`——纯文档推送不触发（macos-26 排队耗时长，省分钟），混合提交（含代码）仍触发；docs/** 不在正向列表维持不触发；workflow 自身变更保留触发。勘误：初版排除模式误写 `!.macos/**`（不存在的目录，排除失效）且 `macos/**/*.md` 不匹配根级 md（GitHub `**` 为任意字符语义），均已修正并经「纯文档推送零触发」验证。

- CI workflow 在 §8 原文基础上为两 job 增 `-DIPC_LAB_ENABLE_BENCH=ON`：M16 bench 冒烟纳入每轮验证（Configure 日志曾实证选项默认 OFF 导致 bench 未纳入，故透传）。
- PLAN §9 可选项「curl support.apple.com 官方版本页快照」未实施（非阻塞项；peer requirement 版本已由 SDK 头探针定稿为 12.0+）。
- M01「可选探索：fork 前 TASK_BOOTSTRAP_PORT 换位」以 `bootstrap_register` 换位替代实现；当前 macOS 运行时拒绝（kr=112），用例恒 skip（守卫留档）。跨进程传 right 的可行路径已由 M02 的 launchd/XPC 模式实证。
- PLAN §4 目录规划中 `run-all.sh` 已补齐（对齐 ubuntu 形状，增 `--sanitize`）。

## 遗留（待用户批复）

- 调研档 §3 问题清单 13 条已按 CI 实证修订（docs 提交 e2645ce，2026-12-26），后续如再获新实证另行提请。
- S1/S2 全部机制已实现并验证；bench 全量数据（非 --quick）可在本地以 `macos/build/apps/ipc_bench` 运行采集。

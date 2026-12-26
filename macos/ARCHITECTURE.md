# macOS 分支架构

## 目录

```
macos/
├── CMakeLists.txt            # 顶层：ipc_lab_add_test（SKIP_RETURN_CODE 77）/ ipc_common /
│                             #   IPC_LAB_SANITIZE→IPC_LAB_SANITIZE_ENABLED 守卫定义
├── CMakePresets.json         # clang-debug / clang-release → macos/build（预设含 bench 开关）
├── cmake/                    # bsd/mach/kqueue/cf/xpc/advance/apple/bench/demo 各机制模块
│                             #   + compiler_checks（AppleClang 闸门；include 顺序：advance 先于 demo）
├── include/ipc_lab/          # 每机制一头（IPC_LAB_<NAME>_H guard + __cplusplus #error）
├── src/common/               # common/error/test/harness → ipc_common STATIC
├── src/ipc/                  # 各机制实现 → ipc_<module> STATIC
├── src/advance/              # S2：mig/（.defs+server_impl）、fileport.c、apple_events.c、pasteboard.c
├── apps/                     # ipc_demo.c（统一演示，--child 分派）、ipc_bench.c（M16 基准）
├── tests/                    # test_<mechanism>.c（注册表式用例 + --child 角色）
└── scripts/                  # check-pure-c.sh（合规）、probe-sdk-apis.sh（SDK 探针）、run-all.sh（一键本地）
```

## 分层

1. **ipc_common**：输出（互斥串行化）、唯一名（pid+单调时钟+序号）、errno 格式化、测试框架（用例注册表 + 用例级 skip 计数：全 skip 套件 `exit 77`，混合套件返回 0）、harness（posix_spawn 自身 + `--child <role>`、`_NSGetExecutablePath`、mkdtemp、超时 SIGKILL 先 TERM 后 KILL）。
2. **机制库**（`ipc_<module>`）：只做机制封装（BSD/Mach/CF/XPC），无测试框架依赖（PUBLIC 链 ipc_common）；S2 advance 库同层（`ipc_mig`/`ipc_fileport`/`ipc_apple_events`/`ipc_pasteboard`）。
3. **测试**：注册表用例 + 子进程角色分派；跨进程用例经 argv 传名/id（唯一名防冲突；共享命名空间用例 `RUN_SERIAL`）。
4. **launchd daemon 角色**（M02/M13）：plist 拉起的 helper 充当服务 listener（daemon），测试进程为 client——launchd 将 MachServices 端口路由给 plist 进程，测试进程抢 listener 收不到对端连接（CI 实证）；daemon 里程碑写文件日志（launchd 下 stdout 不可见），失败时测试回读。

## CI 架构

- 双 job（`build-test` Release + `sanitizer` Debug+ASan/UBSan），`macos-26` arm64；ctest `--verbose` 使 `[SKIP]` 原因落日志。
- 触发过滤：`macos/**` 正向 + `!macos/**.md` 排除（纯文档推送不触发，混合提交仍触发）+ workflow 自身变更；`pull_request` 同一过滤；`workflow_dispatch` 不受限；`concurrency` 取消旧跑。
- 守卫 skip 通道：`IPC_LAB_SANITIZE` 构建定义 `IPC_LAB_SANITIZE_ENABLED`（test_mig 据此 skip）；launchd 依赖用例 bootstrap 失败时经 errbuf 携带 launchctl stderr skip。

## 关键平台结论（CI 实证，详见 RESULTS.md）

### S1 机制
- `LOCAL_PEEREID`/`struct unpcbid` 不存在（FreeBSD 专属）→ 身份用 `LOCAL_PEERPID` + `LOCAL_PEERCRED`。
- `MACH_SEND_Q_FULL`/`MACH_SEND_WOULD_BLOCK` SDK 26 头未定义；满队列 + `MACH_MSG_TIMEOUT_NONE` 默认**无限阻塞**（非立即报错）。
- `mach_msg` 的 `msgh_size` 必须 8 字节对齐；线上消息只上头+payload（否则 `MACH_RCV_TOO_LARGE`）。
- kqueue `EVFILT_MACHPORT` 需注册时 `MACH_RCV_MSG` + `ext[0]/ext[1]`（kevent64 直接代收）；`EVFILT_USER` 输出 `fflags` 为存储值（`NOTE_FFCOPY`），`NOTE_TRIGGER` 不回传。
- XPC C API 的 handler 类型为 block（Clang C 扩展，`xpc_service.c` 唯一例外）；失效经事件错误字典 `XPCError=ConnectionInvalidated`。
- CFMessagePort 回调的 context 需 `CFMessagePortContext.info` 包装（直接传 ctx 指针会得到 NULL info）。

### S2 advance
- MIG（SDK 26 新式产物）：demux 函数名为 `<subsystem>_server`（不带 ServerPrefix，前缀仅作用于例程名）；例程首参必须 mach_port_t；`array[] of int` 不产 C typedef；ASan 与 client stub 合并 SEND+RCV `mach_msg` 死锁 → sanitizer 守卫 skip。
- fileport：SPI 实测可用（fd→port→fd 往返、跨线程经 mach_msg 传 right）；`makeport(-1)` 返回 EINVAL（非 EBADF）。
- Pasteboard：`kPasteboardUnique` SDK 26 不再导出 → 按历史文档值本地 `CFSTR("Apple CFPasteboard unique")` 兜底。
- Apple Events：`AESendMessage` 自发（kAENoReply）headless 可用，行为非确定（守卫覆盖）。

### launchd / XPC（五根因修复链，全部 CI 实证）
- `launchctl bootstrap/bootout` 的域为**单参数** `gui/<uid>`（拆开传参报 Unrecognized target specifier）。
- plist `ProgramArguments` 必须传服务名（缺则 helper `argv[3]==NULL` 退出 99）。
- XPC reply 正道：`xpc_dictionary_create_reply(原始请求)` 构造后回发——普通 dict 回发不构成 reply 且伴随 Connection interrupted。
- listener 收到的 peer 连接事件对象**跨 handler 使用必须 retain**（否则 handler 返回后连接被拆，daemon 进程仍存活）。
- launchd 按需拉起有竞态窗口：首连接的 reply 可能在 daemon accept 前被拆除 → client 以 roundtrip 探活重试吸收。
- `bootstrap_register` 注册 task send right 被拒（kr=112=BOOTSTRAP_NOT_PRIVILEGED）→ M01 跨进程换位用例恒 skip；可行路径为 M02 的 launchd/XPC 模式。

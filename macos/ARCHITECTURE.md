# macOS 分支架构

## 目录（macos/ 全量，76 个文件；`macos/build/` 为构建产物不入库）

```
macos/
├── CMakeLists.txt                      # 顶层构建：ipc_common/机制库/测试注册（ipc_lab_add_test：SKIP_RETURN_CODE 77 + TIMEOUT + RUN_SERIAL）、IPC_LAB_SANITIZE_ENABLED 守卫定义、各 cmake 模块 include（advance 先于 demo）
├── CMakePresets.json                   # clang-debug / clang-release 预设（binaryDir=macos/build，预设含 IPC_LAB_ENABLE_BENCH=ON）
├── PLAN.md                             # 分支实施蓝图（S1/S2 分期、CI 设计、验证判据；§8 为 workflow 全文记录）
├── README.md                           # 分支说明：构建/测试、机制覆盖矩阵（调研档 §1 ↔ 21 项 ctest）、ObjC 映射、演示与基准
├── ARCHITECTURE.md                     # 本文件：目录/分层/CI 架构/关键平台结论
├── RESULTS.md                          # 验收结果与 SDK 探针留档、记录性偏差（对 PLAN.md）
├── code-readme.md                      # 代码导读（按依赖顺序阅读）+ 平台结论速查表
├── apps/
│   ├── ipc_demo.c                      # 统一演示：串跑 S1+S2 机制（--child 分派；MIG 演示随 IPC_DEMO_HAS_MIG 条件编译）
│   └── ipc_bench.c                     # M16 往返基准：mach_msg/pipe/uds/shm+sem 四链路（--quick CI 冒烟，默认 2000 迭代）
├── cmake/
│   ├── compiler_checks.cmake           # AppleClang 闸门（非 AppleClang FATAL_ERROR）+ 告警旗标 + ipc_lab_apply_c_flags
│   ├── bsd.cmake                       # S1 步骤2：M05 pipe_fifo / M06 af_unix / M07 sysv_shm / M08 posix_shm 四库四测试
│   ├── mach.cmake                      # S1 步骤3：M01 mach_port 库 + test_mach_port
│   ├── kqueue.cmake                    # S1 步骤3：M09 kqueue 库 + test_kqueue_ipc
│   ├── cf.cmake                        # S1 步骤4：M03 CFMessagePort / M04 分布式通知
│   ├── xpc.cmake                       # S1 步骤4 + S2：M02 XPC/launchd + M13 test_launchd + M01 跨进程补充（test_mach_port_cross）
│   ├── advance.cmake                   # S2-8a：M11 mig 生成桩（configure 期 mig，生成物在 build/mig）+ M12 fileport
│   ├── apple.cmake                     # S2-8c：M14 Apple Events / M15 Pasteboard（framework 链接）
│   ├── bench.cmake                     # S2-8d：M16 ipc_bench（IPC_LAB_ENABLE_BENCH 门控）+ ipc_bench_smoke 冒烟用例
│   └── demo.cmake                      # S1 步骤6：ipc_demo（链接全部机制库；TARGET ipc_mig 判定须在 advance 之后 include）
├── include/ipc_lab/                    # 每机制一头（IPC_LAB_<NAME>_H guard + __cplusplus #error；MIG 头为构建期生成物，不在此目录）
│   ├── common.h                        # 通用工具：输出/唯一名/全量读写循环/env 开关/单调时钟
│   ├── error.h                         # errno 格式化（ipc_format_last_errno）
│   ├── test.h                          # 测试框架：IPC_ASSERT/IPC_ASSERT_MSG/IPC_SKIP(77)/IPC_SKIP_FMT/用例注册表
│   ├── harness.h                       # 跨进程 harness：posix_spawn 自身 + --child、mkdtemp、超时清理、自路径
│   ├── mach_port.h                     # M01：port pair/qlimit、内联/OOL 数据/OOL port 收发、死名通知
│   ├── kqueue_ipc.h                    # M09：kq 创建与 EVFILT_READ/MACHPORT/PROC/USER 注册与等待
│   ├── pipe_fifo.h                     # M05：pipe/mkfifo、O_NONBLOCK 收发
│   ├── af_unix_ipc.h                   # M06：stream/DGRAM、SCM_RIGHTS 传 fd、对端身份
│   ├── sysv_shm.h                      # M07：shmget/shmat + XSI 信号量封装
│   ├── posix_shm.h                     # M08：shm_open/mmap + named sem（deprecated pragma 集中封装）
│   ├── cf_message_port.h               # M03：CFMessagePort local/remote/reply/invalidation 封装（context 包装）
│   ├── cf_notify.h                     # M04：分布式通知 post/observe/注销
│   ├── xpc_service.h                   # M02+M13：XPC client/listener/reply、plist 写入器（服务名/log 路径可选参）、bootstrap/bootout/kickstart/print_pid
│   ├── probes.h                        # M10b：负向/正向能力探针接口
│   ├── fileport.h                      # M12：fd↔port SPI 封装（__has_include 守卫 ENOSYS 存根）
│   ├── apple_events.h                  # M14：AESendMessage 自发（kAENoReply）封装
│   └── pasteboard.h                    # M15：私有唯一剪贴板封装（kPasteboardUnique 本地兜底）
├── scripts/
│   ├── check-pure-c.sh                 # 纯 C17 合规扫描（禁 C++ 源/禁 enable_language(CXX)/链接白名单），ctest 用例 check_pure_c
│   ├── probe-sdk-apis.sh               # SDK API 探针（markdown 表进 CI 日志），ctest 用例 probe_sdk_apis
│   └── run-all.sh                      # 本地一键 configure+build+ctest（--release/--bench/--sanitize 扩展）
├── src/
│   ├── common/
│   │   ├── common.c                    # 输出互斥串行化、唯一名（pid+单调时钟+序号）、全量读写循环、env 开关
│   │   ├── error.c                     # errno 环形缓冲格式化
│   │   ├── test.c                      # 用例注册表 + 用例级 skip 计数（全 skip 套件 exit 77、混合套件返回 0）
│   │   └── harness.c                   # posix_spawn 自身 + --child 分派、_NSGetExecutablePath、mkdtemp、超时 SIGKILL
│   ├── advance/
│   │   ├── mig/
│   │   │   ├── ipc_mig.defs            # M11 MIG 接口定义（ServerPrefix/UserPrefix；例程首参必须 mach_port_t）
│   │   │   └── ipc_mig_server_impl.c   # M11 server 侧用户实现（生成的桩分发到此；生成头在 build/mig）
│   │   ├── apple_events.c              # M14：AESendMessage 自发（kAENoReply）封装
│   │   ├── fileport.c                  # M12：fileport_makeport/makefd 封装（__has_include 守卫 ENOSYS 存根）
│   │   └── pasteboard.c                # M15：私有唯一剪贴板封装（kPasteboardUnique 本地兜底）
│   └── ipc/
│       ├── mach_port.c                 # M01：mach_msg 全语义（msgh_size 8 字节对齐；死名通知家族 PORT_DELETED/DESTROYED/DEAD_NAME）
│       ├── kqueue_ipc.c                # M09：kevent64 代收模式（MACHPORT ext[0]/ext[1]+MACH_RCV_MSG）、USER 存值语义
│       ├── pipe_fifo.c                 # M05：pipe/FIFO、O_NONBLOCK、EPIPE/SIGPIPE 双路径
│       ├── af_unix_ipc.c               # M06：SCM_RIGHTS（cmsghdr 手工组装）、LOCAL_PEERPID/LOCAL_PEERCRED
│       ├── sysv_shm.c                  # M07：SysV 共享内存 + XSI 信号量
│       ├── posix_shm.c                 # M08：POSIX shm + named sem（deprecated pragma 集中封装）
│       ├── probes.c                    # M10b：运行时探针（sem_init ENOSYS、抽象命名空间、LOCAL_PEERCRED）
│       ├── cf_message_port.c           # M03：CFMessagePortContext 包装、dispatch queue、reply/invalidation
│       ├── cf_notify.c                 # M04：CFNotificationCenter 分布式通知（distnoted）
│       └── xpc_service.c               # M02+M13：XPC 封装、plist 写入器（helper_arg0..4 可选参）、bootstrap/bootout/kickstart/print_pid
└── tests/
    ├── test_toolchain_spike.c          # 步骤1：工具链/框架/harness 冒烟（9 例；--child noop 分派形态）
    ├── test_common.c                   # M10：公共库单元（6 例：唯一名/errno/self_path/tempdir/child_spawn）
    ├── test_pipe_fifo.c                # M05：6 例（basic_rw/nonblocking/epipe/sigpipe/fifo 等）
    ├── test_af_unix_ipc.c              # M06：6 例（stream/DGRAM/SCM_RIGHTS/对端身份等）
    ├── test_sysv_shm.c                 # M07：3 例（双进程 ping-pong/互斥计数等）
    ├── test_posix_shm.c                # M08：3 例（shm+mmap/named sem 握手等）
    ├── test_mach_port.c                # M01：6 例（roundtrip/OOL 数据/OOL port/qlimit 超时/死名）
    ├── test_mach_port_cross.c          # M01 补充：bootstrap 换位跨进程（1 例；kr=112 恒 skip）
    ├── test_kqueue_ipc.c               # M09：5 例（READ/MACHPORT 代收/PROC/USER）
    ├── test_probes.c                   # M10b：6 例（编译期契约 + 运行时探针）
    ├── test_cf_message_port.c          # M03：2 例（roundtrip+dispatch / invalidation 子进程）
    ├── test_cf_notify.c                # M04：1 例（post/observe/注销负向）
    ├── test_xpc_service.c              # M02：5 例（roundtrip/reconnect/fd/endpoint/peer-requirement；daemon 架构）
    ├── test_launchd.c                  # M13：1 例（KeepAlive/kickstart -k 重启/pid 解析；daemon 里程碑日志）
    ├── test_mig.c                      # M11：2 例（RPC 往返/失效目标；sanitizer 守卫 skip）
    ├── test_fileport.c                 # M12：3 例（fd 往返/跨线程传 right/非法 fd 负向）
    ├── test_apple_events.c             # M14：1 例（自发 no-reply；headless 行为非确定，守卫覆盖）
    └── test_pasteboard.c               # M15：1 例（私有剪贴板写读/sequence）
```

ctest 合计 21 项：上列 18 个二进制套件（用例数如注释，源自最终绿 run 的 [CASE] 统计）+ `check_pure_c`（脚本）+ `probe_sdk_apis`（脚本）+ `ipc_bench_smoke`（bench 冒烟）。`macos/build/` 为构建产物目录（presets binaryDir），不入库。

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

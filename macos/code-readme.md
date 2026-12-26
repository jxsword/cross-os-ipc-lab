# macOS 分支代码导读

按依赖顺序阅读；每节标注对应机制与测试。

## 1. 公共库（先读）

- `src/common/common.c` —— 输出（互斥串行化）、唯一名 `ipc_make_unique_name`（pid+单调时钟+序号）、`ipc_write_full`/`ipc_read_full`（EINTR/部分读写循环）。
- `src/common/error.c` —— errno 环形缓冲格式化。
- `src/common/test.c` —— 用例注册表框架；**用例级 skip 计数**（先做检查后 skip 的用例也计入 skip_cases），`ipc_test_finish`：全 skip 套件返回 77（ctest SKIP_RETURN_CODE）、混合套件返回 0——CI 实证教训：仅按 passes==0 判定会让全 skip 套件误报 Passed（test_xpc_service 教训）。
- `src/common/harness.c` —— **跨进程基石**：`posix_spawn` 自身 + `--child <role>` argv 分派（子进程独立进程组）；`_NSGetExecutablePath`+realpath 自路径；`ipc_child_wait` 超时先 TERM 后 `killpg` KILL；`mkdtemp` 临时目录 + `nftw` 递归删除。

## 2. BSD 批量（步骤 2）

- `src/ipc/pipe_fifo.c` + `tests/test_pipe_fifo.c` —— M05：EPIPE 双路径（SIG_IGN 断言 errno / 默认处置子进程 141 退出码）。
- `src/ipc/af_unix_ipc.c` + `tests/test_af_unix_ipc.c` —— M06：SCM_RIGHTS（cmsghdr 手工组装）、`LOCAL_PEERPID`+`LOCAL_PEERCRED` 对端身份（**无 LOCAL_PEEREID**——SDK 26 实证，调研档 #2）。
- `src/ipc/sysv_shm.c` + `tests/test_sysv_shm.c` —— M07：shmid/semid 经 argv 传子进程；XSI 信号量双子进程互斥计数。
- `src/ipc/posix_shm.c` + `tests/test_posix_shm.c` —— M08：`sem_*` 集中封装（pragma 屏蔽 deprecated）；go/done 双信号量握手防父进程自消费。

## 3. Mach/kqueue（步骤 3）

- `src/ipc/mach_port.c` + `tests/test_mach_port.c` —— M01：**msgh_size 8 字节对齐**；线上消息只上头+payload（否则 `MACH_RCV_TOO_LARGE`）；满队列 `MACH_MSG_TIMEOUT_NONE` **无限阻塞**（CI 实证）→ 测试只用 `MACH_SEND_TIMEOUT`；死名通知接受 `MACH_NOTIFY_PORT_DELETED/DESTROYED/DEAD_NAME` 家族（`mach_port_destroy` 触发 PORT_DELETED，CI 实证 id=0x41）。
- `src/ipc/kqueue_ipc.c` + `tests/test_kqueue_ipc.c` —— M09：`EVFILT_MACHPORT` 注册即给 `ext[0]/ext[1]`+`MACH_RCV_MSG`（kevent64 **代收**，Apple kqueue(2) 契约）；`EVFILT_USER` 以 `NOTE_FFCOPY` 存值、输出 fflags=存储值。
- `src/ipc/probes.c` + `tests/test_probes.c` —— M10b：编译期契约（`__has_include`、`SO_PEERCRED` 未定义、`LOCAL_PEERCRED/PEERPID` 已定义）+ 运行时探针。

## 4. CF/XPC（步骤 4）

- `src/ipc/cf_message_port.c` + `tests/test_cf_message_port.c` —— M03：**context 包装**（`CFMessagePortContext.info` 传用户指针，直接传 ctx 会得 NULL info——UBSan 实证）；dispatch queue 替代 RunLoop。
- `src/ipc/cf_notify.c` + `tests/test_cf_notify.c` —— M04：distnoted 广播；注销负向断言（post 未注册名）。
- `src/ipc/xpc_service.c` + `tests/test_xpc_service.c` —— M02：**launchd 标准 daemon 架构**（plist 拉起的 helper 当服务 listener、测试当 client——测试进程抢 listener 收不到对端连接，CI 实证）；**handler 为 block**（Clang C 扩展，唯一例外，留档）；listener 事件收到**对端连接**（非消息）→ 对端连接**必须 retain** 后再设处理器并 resume；**reply 正道 = `xpc_dictionary_create_reply(原始请求)`**（普通 dict 回发不构成 reply 且伴随 Connection interrupted）；plist 运行时生成（ProgramArguments 须含服务名）+ `launchctl bootstrap gui/<uid>`（**单参数域**；失败经 errbuf 携带 launchctl stderr skip）；五用例：roundtrip / reconnect / fd 传递（`xpc_fd_create`→`xpc_fd_dup` 读验）/ endpoint（daemon 匿名 listener → client 请求 get-endpoint → create_reply 回 offer → `create_from_endpoint` 反向通信）/ peer requirement（daemon 侧设 requirement，拒绝则按 PLAN §12 降级 skip）；launchd 按需拉起竞态以 roundtrip 探活重试吸收。
- `tests/test_mach_port_cross.c` —— M01 补充：bootstrap 换位跨进程 send-right（skip 守卫）。

## 5. 合规与收尾（步骤 5/6）

- `scripts/check-pure-c.sh` —— 纯 C17 扫描（无 mapfile 兼容、剥引号 tokenize）。
- `scripts/probe-sdk-apis.sh` —— SDK 探针（markdown 表；结果见 `RESULTS.md`）。
- `scripts/run-all.sh` —— 本地一键 configure+build+ctest（`--release/--bench/--sanitize` 扩展）。
- `apps/ipc_demo.c` —— 统一演示（`--child` 分派；XPC 以 SKIP 提示；S2 机制随 `IPC_DEMO_HAS_MIG` 条件编译）。

## 6. S2 advance 批量（步骤 8）

- `src/advance/mig/ipc_mig.defs` + `cmake/advance.cmake` + `tests/test_mig.c` —— M11：configure 期 `mig` 生成桩；**demux 函数名为 `<subsystem>_server`（不带 ServerPrefix）**，前缀仅作用于例程名 `ipc_mig_srv_*`；例程**首参必须 mach_port_t**；`array[] of int` 不产 typedef（内建 int 例程规避）；ASan 与合并 SEND+RCV stub 死锁 → sanitizer 构建守卫 skip（`IPC_LAB_SANITIZE_ENABLED`）。
- `src/advance/fileport.c` + `tests/test_fileport.c` —— M12：fd↔port SPI；`makeport(-1)` 返回 **EINVAL**（非 EBADF）；`__has_include` 守卫 ENOSYS 存根。
- `src/ipc/xpc_service.c`（KeepAlive plist/kickstart/print_pid）+ `tests/test_launchd.c` —— M13：`KeepAlive`+`ThrottleInterval`、`launchctl kickstart -k` 重启验证（pid 变化 + 重连 roundtrip，daemon 里程碑文件日志 + SIGTERM 捕获留档）。
- `src/advance/apple_events.c` + `tests/test_apple_events.c` —— M14：AESendMessage 自发（kAENoReply）；headless 行为非确定（守卫覆盖）。
- `src/advance/pasteboard.c` + `tests/test_pasteboard.c` —— M15：`kPasteboardUnique` **SDK 26 不再导出**（本地 CFSTR 兜底）；私有唯一剪贴板。
- `apps/ipc_bench.c` + `cmake/bench.cmake` —— M16：mach_msg/pipe/uds/shm 往返基准（`IPC_LAB_ENABLE_BENCH` 门控，`--quick` CI 冒烟）。

## 平台结论速查（全部 CI 实证）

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

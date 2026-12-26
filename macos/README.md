# macos — 跨平台 IPC 实验（macOS 分支）

纯 **C17 + AppleClang + CMake** 实现的 macOS IPC 机制研究分支（详见 `PLAN.md`）。
编译/测试经 GitHub Actions（`macos-26`，arm64）验证；本地无需 macOS。
S1（M01–M10b）与 S2（M11–M16）均已交付；最终验收：ctest 21 项双 job（Release + ASan/UBSan）全绿。

## 构建

```bash
cmake -S macos -B macos/build -DCMAKE_BUILD_TYPE=Release -DIPC_LAB_ENABLE_BENCH=ON
cmake --build macos/build --parallel
ctest --test-dir macos/build --output-on-failure --verbose
```

presets：`clang-debug` / `clang-release`（binaryDir = `macos/build`，预设已含 bench 开关）。
sanitizer：`-DIPC_LAB_SANITIZE=address,undefined`（同时定义 `IPC_LAB_SANITIZE_ENABLED` 供守卫 skip）。
bench：`-DIPC_LAB_ENABLE_BENCH=ON`（`apps/ipc_bench` + `ipc_bench_smoke` 冒烟用例）。
本地一键：`bash macos/scripts/run-all.sh [--release] [--bench] [--sanitize]`。

## 测试

- 一律经 ctest（CI 加 `--verbose` 使 `[SKIP]` 原因落日志）；skip 用例 `exit 77`（`IPC_SKIP`）。
- 当前 21 项：15 机制/框架套件 + `check_pure_c`（纯 C17 合规扫描）+ `probe_sdk_apis`（SDK 探针）+ `ipc_bench_smoke` 等；skip 判定按「用例级 skip 计数」（`ipc_test_finish`：全 skip 套件返回 77，混合套件返回 0）。
- **CI 触发策略**：`push`/`pull_request` 的 paths 过滤排除 `macos/**.md`——纯文档推送不触发（macos-26 排队耗时长），混合提交（含代码）仍触发；docs/** 不在正向列表；workflow 自身变更保留触发。

## 机制覆盖矩阵（调研档 §1 ↔ 本分支）

| 机制 | 实现 | ctest 用例 | 备注 |
|---|---|---|---|
| Mach port / mach_msg | ✅ M01 | `test_mach_port`、`test_mach_port_cross` | 内联/OOL 数据/OOL port/qlimit/超时/死名通知；跨进程换位用例因 `bootstrap_register` 运行时拒绝（kr=112）恒 skip；可行路径见 M02 launchd/XPC |
| XPC C API + launchd | ✅ M02 | `test_xpc_service` | **launchd 标准 daemon 架构**（plist 拉起的 helper 当服务 listener）；plist 运行时生成 + `launchctl bootstrap gui/<uid>`（单参数域）；roundtrip/reconnect/fd/endpoint/peer-requirement 五用例（前四真实通过，peer-requirement 按 §12 降级 skip） |
| CFMessagePort / CFMachPort | ✅ M03 | `test_cf_message_port` | 具名注册无需 plist；dispatch queue / reply / invalidation |
| 分布式通知 | ✅ M04 | `test_cf_notify` | distnoted；post/observe/注销负向 |
| pipe / FIFO | ✅ M05 | `test_pipe_fifo` | O_NONBLOCK / EPIPE / SIGPIPE（141 退出码实证） |
| AF_UNIX | ✅ M06 | `test_af_unix_ipc` | stream/DGRAM、SCM_RIGHTS、LOCAL_PEERPID+LOCAL_PEERCRED |
| SysV SHM + XSI sem | ✅ M07 | `test_sysv_shm` | shmget/shmat/semop 双进程 ping-pong、互斥计数 |
| POSIX shm + mmap | ✅ M08 | `test_posix_shm` | shm_open/ftruncate/MAP_SHARED、named sem（deprecated 集中封装） |
| kqueue 统一事件面 | ✅ M09 | `test_kqueue_ipc` | EVFILT_READ/MACHPORT（代收模式）/PROC/USER |
| 公共库/harness | ✅ M10 | `test_common`、`test_toolchain_spike` | posix_spawn+`--child` 分派、唯一名、超时 SIGKILL |
| 负向能力探针 | ✅ M10b | `test_probes`、`probe_sdk_apis` | mqueue/sem_init/SO_PEERCRED/抽象命名空间 |
| MIG 生成桩 RPC | ✅ M11（S2） | `test_mig` | Release 真实通过；sanitizer 守卫 skip（ASan×合并 send+rcv stub 死锁，exit 77） |
| fileport fd↔port | ✅ M12（S2） | `test_fileport` | SPI 实测可用；`makeport(-1)` 返回 EINVAL（非 EBADF） |
| launchd 生命周期强化 | ✅ M13（S2） | `test_launchd` | KeepAlive/ThrottleInterval/`kickstart -k` 重启验证（真实通过） |
| Apple Events | ✅ M14（S2） | `test_apple_events` | AESendMessage 自发；headless 行为非确定（一绿一 skip，守卫覆盖） |
| Pasteboard C API | ✅ M15（S2） | `test_pasteboard` | 私有唯一剪贴板写读；SDK 26 不再导出 `kPasteboardUnique`（本地 CFSTR 兜底） |
| 基准 + 能力探针 | ✅ M16（S2） | `ipc_bench_smoke`、`probe_sdk_apis` | mach_msg/pipe/uds/shm 往返基准（`IPC_LAB_ENABLE_BENCH`）；bootstrap_register/fileport 探针 |
| App Sandbox | ❌ 未实施 | — | CI 无沙箱/签名环境，`sandbox-exec` 已弃用；原理见调研档 §6 |

## ObjC-only 机制映射（README 限定纯 C，不实现）

| ObjC API | C 等价实现 |
|---|---|
| NSXPCConnection | XPC C API（M02） |
| NSMachPort / NSPort | mach_msg（M01） |
| DO / NSConnection | 禁用（调研档 §7/§11 已定性） |
| NSDistributedNotificationCenter | CFNotificationCenter（M04） |
| NSPasteboard | Pasteboard C API（S2 M15，skip 守卫） |

## S2（已完成）

M11 MIG、M12 fileport、M13 launchd 生命周期、M14 Apple Events、M15 Pasteboard、M16 基准——全部实现并经双 job 验证；实证结论见 `RESULTS.md`。

## 演示与基准

```bash
macos/build/apps/ipc_demo          # 串跑全部已实现机制（S1+S2；MIG 随 IPC_DEMO_HAS_MIG 条件编译）
macos/build/apps/ipc_demo --list   # 列出机制
macos/build/apps/ipc_bench         # M16 往返基准（--quick CI 冒烟；默认 2000 迭代）
```

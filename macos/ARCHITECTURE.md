# macOS 分支架构

## 目录

```
macos/
├── CMakeLists.txt            # 顶层：ipc_lab_add_test（SKIP_RETURN_CODE 77）/ ipc_common
├── CMakePresets.json         # clang-debug / clang-release → macos/build
├── cmake/                    # bsd/mach/kqueue/cf/xpc/demo 各机制模块 + compiler_checks（AppleClang 闸门）
├── include/ipc_lab/          # 每机制一头（IPC_LAB_<NAME>_H guard + __cplusplus #error）
├── src/common/               # common/error/test/harness → ipc_common STATIC
├── src/ipc/                  # 各机制实现 → ipc_<module> STATIC
├── apps/ipc_demo.c           # 统一演示（--child 分派）
├── tests/                    # test_<mechanism>.c（注册表式用例 + --child 角色）
└── scripts/                  # check-pure-c.sh（合规）、probe-sdk-apis.sh（SDK 探针）
```

## 分层

1. **ipc_common**：输出（互斥串行化）、唯一名（pid+单调时钟+序号）、errno 格式化、harness（posix_spawn 自身 + `--child <role>`、`_NSGetExecutablePath`、mkdtemp、超时 SIGKILL 先 TERM 后 KILL）。
2. **机制库**（`ipc_<module>`）：只做机制封装（BSD/Mach/CF/XPC），无测试框架依赖（PUBLIC 链 ipc_common）。
3. **测试**：注册表用例 + 子进程角色分派；跨进程用例经 argv 传名/id（唯一名防冲突；共享命名空间用例 `RUN_SERIAL`）。

## 关键平台结论（CI 实证，详见 RESULTS.md）

- `LOCAL_PEEREID`/`struct unpcbid` 不存在（FreeBSD 专属）→ 身份用 `LOCAL_PEERPID` + `LOCAL_PEERCRED`。
- `MACH_SEND_Q_FULL`/`MACH_SEND_WOULD_BLOCK` SDK 26 头未定义；满队列 + `MACH_MSG_TIMEOUT_NONE` 默认**无限阻塞**（非立即报错）。
- `mach_msg` 的 `msgh_size` 必须 8 字节对齐；线上消息只上头+payload（否则 `MACH_RCV_TOO_LARGE`）。
- kqueue `EVFILT_MACHPORT` 需注册时 `MACH_RCV_MSG` + `ext[0]/ext[1]`（kevent64 直接代收）；`EVFILT_USER` 输出 `fflags` 为存储值（`NOTE_FFCOPY`），`NOTE_TRIGGER` 不回传。
- XPC C API 的 handler 类型为 block（Clang C 扩展，`xpc_service.c` 唯一例外）；失效经事件错误字典 `XPCError=ConnectionInvalidated`。
- CFMessagePort 回调的 context 需 `CFMessagePortContext.info` 包装（直接传 ctx 指针会得到 NULL info）。

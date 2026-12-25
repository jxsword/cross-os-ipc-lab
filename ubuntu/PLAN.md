# Ubuntu (Linux) 系统 IPC 实现研究 — 实施规划（自包含落盘版）

- 状态：v1.5（v1.4 基线已全部执行并通过 §14.2 验收；2026-12-25 追加 §15「补充开发测试任务 S8」，决策已确认，待执行）
- 分支：`ubuntu`（基线 HEAD `7d6e38d`，工作区干净）
- 开发目录：`ubuntu/`
- 构建目录：`ubuntu/build/`（根 `.gitignore` 的 `build/` 规则已覆盖该路径）
- 计划落盘：本文件即完整实施基线；新会话收到【正式开发】后，先将本文件原文落盘为 `ubuntu/PLAN.md` 并随首批提交进入仓库
- 依据：`README.md`、`docs/Linux-IPC机制调研.md`（全文 1323 行）、`docs/三大系统IPC原理对比专题报告.md` 口径；工程范式已内联于本文件，无需依赖其他会话或 `win` 分支

---

## 0. Context（背景、目标与自包含执行契约）

### 0.1 为什么做这件事

本仓库 `cross-os-ipc-lab-ubuntu` 研究主流操作系统（macOS / Linux / Windows）IPC 的所有实现方式；按分支划分开发：`win` / `ubuntu` / `macos`，分别在同名子目录开发，使用 CMake 构建、纯 C17 编程语言、对应平台默认编译器（macOS clang、Ubuntu gcc、Windows MSVC）。当前 `ubuntu` 分支只有 `README.md` 与 `docs/` 下 5 份调研文档，尚无代码。本规划把 `docs/Linux-IPC机制调研.md` 的原理与证据清单转化为可在当前 Ubuntu 26.04.1 / WSL2 环境中重复构建、自动验证、如实记录限制的实验工程。

### 0.2 原仓库硬性约束（必须逐条遵守）

1. 只能在当前 `ubuntu` 分支、`ubuntu/` 子目录开发；构建目录 `ubuntu/build/`。
2. 使用 CMake + gcc；C 语言标准 C17；禁止 C++ 源文件、C++ 库依赖与 C++ 运行时依赖。
3. 所有 IPC 实现必须使用标准 C 语言库和系统 API，**禁止引用第三方库**；测试框架用纯 C（本计划自建，比 README 更严格，不引入 cmocka/unity/check）。
4. 调研文档属于原理/证据材料，不编写程序代码；文档修正须先经用户审核（本计划 L1–L8 已审核确认），以独立 commit 提交，不与代码提交混在一起。
5. 不伪造支持：环境不允许的机制一律以 CTest 退出码 77（SKIP）并记录实际 errno，不修改系统级配置（sysctl、seccomp、挂载、内核模块）。

### 0.3 自包含说明

本文件包含完整环境实测基线、全部已确认决策、文档审核项 L1–L8（含行号与改法）、M01–M16 机制矩阵、文档 §1.2 全部 24 行映射、目录与构建设计、公共基础设计、Phase 1–6 步骤、测试/门控/验收矩阵、风险回退与新会话提示词（附录 A）。**新会话只需读取本文件即可完整执行，无需本会话历史**；文中涉及的环境数值均已实测，并附复验命令（§1.2）。

> 版本记录：
> - v0.1：建立完整规划基线，含环境实测、调研文档审核项 L1–L8、M01–M16 机制覆盖矩阵、工程设计与验证矩阵。
> - v1.0：用户确认全部决策（L1–L8 全部采纳、落盘 `ubuntu/PLAN.md`、M13/M14 采用「探针 + 最小纯 C 实现」），详见第 12 节；本文件转为实施基线，无待确认事项。
> - v1.1（复审 R1，技术/API 精度）：新增 gcc 编译器闸门、`<linux/io_uring.h>` UAPI 自足性与 `IORING_SETUP_*` 版本窗口、memfd sealing、`SO_PASSCRED`/`SO_PEERCRED` 适用范围、`mq_notify` 一次性语义、`signalfd` 掩码前置条件、`pidfd_getfd` 权限与 Phase 1 探针清单。
> - v1.2（复审 R2，工程/测试可靠性）：修正双进程夹克的 `fork` 后异步信号安全、`PR_SET_PDEATHSIG` 竞态与 `setpgid` 双方调用；禁用 `alarm()` 改用单调时钟超时；补充 Phase 1 闸门判定表、`check-pure-c.sh` 扫描边界与 `RESULTS.md` 结构。
> - v1.3（复审 R3，规格/覆盖一致性）：补齐文档 §1.2 全部机制行到 M01–M16 的映射表；明确 M15 属 L0「共享字节载体/文件锁辅助」而非专门 IPC（与文档 §1.1 边界一致）；清理已确认决策后的陈旧表述并修正文档变更的图渲染校验风险。
> - v1.4（自包含落盘）：新增 §0 Context 与硬性约束、§1.2 环境复验命令、§14 新会话执行入口与端到端验收清单、附录 A 新会话提示词；内联工程范式，不依赖当前会话历史或 `win` 分支。本会话不执行计划。

---

## 1. 环境与约束实测基线

| 项目 | 实测结果（2026-12-25） |
|---|---|
| 仓库/分支 | `cross-os-ipc-lab-ubuntu`，当前分支 `ubuntu`，HEAD `7d6e38d`；`ubuntu/` 与 `ubuntu/build/` 尚不存在 |
| 操作系统 | Ubuntu 26.04.1 LTS (Resolute Raccoon)，x86_64；`uname -a`：`6.18.58.1-microsoft-standard-WSL2` |
| 运行环境 | WSL2（`/etc/wsl.conf`：`systemd=true`，默认用户 `ssy`，`/mnt/c` 为 DrvFs）；`/proc/version` 为 Microsoft WSL2 内核 |
| 编译器 | `gcc (Ubuntu 16-20260322-1ubuntu1.1) 16.0.1 20260322 (experimental)`，支持 `-std=c17` |
| 构建工具 | CMake 4.4.3、GNU Make 4.4.1、pkg-config 2.5.1、glibc 2.43 |
| 内核配置 | 无 `/boot/config-*`，但 `/proc/config.gz` 可读：`CONFIG_SYSVIPC=y`、`CONFIG_POSIX_MQUEUE=y`、`CONFIG_POSIX_MQUEUE_SYSCTL=y`、`CONFIG_IPC_NS=y`、`CONFIG_IO_URING=y`、`CONFIG_MEMFD_CREATE=y`、`CONFIG_SHMEM=y`、`CONFIG_TMPFS=y`、`CONFIG_FUTEX=y`、`CONFIG_USER_NS=y`、`CONFIG_PID_NS=y` |
| 挂载与 sysctl | `/dev/mqueue` 已挂载 mqueue；`/dev/shm` 已挂载 tmpfs；`msg_default=10`、`msg_max=10`、`msgsize_default=8192`、`msgsize_max=8192`、`queues_max=256`；SysV `msgmax=8192`、`msgmnb=16384`、`shmmax` 极大；`/proc/sys/kernel/io_uring_disabled=0` |
| 沙箱/权限 | 当前进程 `Seccomp: 2`（filter 模式，1 个 filter）；`unshare -i true` 返回 `EPERM`（即便 `CONFIG_IPC_NS=y`）；`docker` 未安装；无 `/dev/binder` |
| 头文件与链接 | `<mqueue.h>`、`<pthread.h>`、`<semaphore.h>`、`<sys/{msg,shm,sem,mman,eventfd,signalfd,timerfd,wait,prctl}.h>`、`<linux/io_uring.h>`、`<stdatomic.h>`、`<threads.h>` 均存在；glibc 2.43 已将 pthread/rt 合入 libc，`-pthread` 足够（`-lrt`/`-lpthread` 仅剩 8 字节空桩） |
| 缺失的可选组件 | 无 `liburing.h`/`liburing-dev`；无 `cmocka`/`check`/`unity` 等 C 测试框架；`dbus-daemon` 未在默认测试依赖内 |
| 语言/依赖约束 | 纯 C17（`__STDC_VERSION__ == 201710L`）；禁止 C++ 源文件、C++ 库/运行时与第三方库；仅用标准 C 库 + Linux/glibc 系统 API；自建轻量纯 C 测试框架 |

### 1.1 对构建方案的含义

1. CMake 顶层放 `ubuntu/CMakeLists.txt`，配置命令 `cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug`；构建 `cmake --build ubuntu/build`；测试 `ctest --test-dir ubuntu/build --output-on-failure`。
2. `project(cross_os_ipc_lab_ubuntu LANGUAGES C)` 只启用 C，并以 `if(NOT CMAKE_C_COMPILER_ID STREQUAL "GNU") message(FATAL_ERROR ...)` 固化 gcc 编译器约束（对齐 README「ubuntu 默认 gcc」）；`CMAKE_C_STANDARD 17`、`CMAKE_C_STANDARD_REQUIRED ON`、`CMAKE_C_EXTENSIONS OFF`（gcc 为 `-std=c17`）；全局定义 `_GNU_SOURCE`（已隐含 `_POSIX_C_SOURCE=200809L`）以启用 `mkfifo`/`shm_open`/`memfd_create`/`pidfd_open`/`signalfd`/`mq_*`/`F_OFD_SETLK` 等声明；警告 `-Wall -Wextra -Wpedantic -Wformat=2 -Wshadow`，不全局 `-Werror`。
3. 链接 `find_package(Threads REQUIRED)` 提供的 `-pthread`；不链接 `-lstdc++`，不引入任何第三方库；`io_uring` 用 `<linux/io_uring.h>`（本机 UAPI 已含 `struct io_uring_sqe`/`io_uring_cqe`、`IORING_SETUP_*`、`IORING_FEAT_*` 与 `IORING_OP_*` 枚举，无需 `liburing.h`）+ `syscall(__NR_io_uring_setup/enter/register)` 裸系统调用封装。
4. 每个机制独立静态库 + 独立测试可执行文件，避免单点失败阻塞全部构建；统一 `apps/ipc_demo.c` 角色化演示。
5. `scripts/check-pure-c.sh` 注册为 CTest 用例，扫描 `ubuntu/`（排除 `ubuntu/build/` 与 `ubuntu/build-release/`）下无 `.cpp/.cc/.cxx/.hpp/.hh`、CMake 未启用 CXX、链接目标仅含系统库白名单（`c`/`pthread`/`rt`/`m`/`dl`）且不含第三方 `.so`/`.a` 绝对路径。

### 1.2 环境复验命令（新会话只读核验，确认环境未漂移）

```bash
uname -a; cat /etc/os-release; gcc --version | head -1; cmake --version | head -1; ldd --version | head -1
zcat /proc/config.gz | grep -E 'CONFIG_(SYSVIPC|POSIX_MQUEUE|IPC_NS|IO_URING|MEMFD_CREATE|SHMEM|TMPFS|FUTEX|USER_NS|PID_NS)='
mount | grep -E 'mqueue|/dev/shm'; head -n 20 /proc/sys/fs/mqueue/* /proc/sys/kernel/io_uring_disabled /proc/sys/kernel/msgmax /proc/sys/kernel/msgmnb
grep -E '^Seccomp' /proc/self/status; unshare -i true; echo "unshare_exit=$?"
ls -l /usr/include/linux/io_uring.h /usr/include/mqueue.h /usr/include/sys/eventfd.h /usr/include/sys/signalfd.h /usr/include/sys/timerfd.h
git status --short --branch; git log -1 --oneline
```

> 若复验结果与 §1 基线不一致，先按「实际结果」更新 `ubuntu/RESULTS.md` 与本计划的环境表，再继续；不擅自修改系统配置以迎合计划。

---

## 2. 调研文档口径与适用范围

已完整读取 `README.md` 与 `docs/Linux-IPC机制调研.md`（正文 §1–§15、图组 26 张、图预算表、引用来源 [1]–[17]、偏差核验摘要）。采用口径：

- 文档的 L0~L3 分层、12+6 维、5 要素标注（内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期）、证据分级 S/A/B/C 均作为规划基线。
- 本项目实现**用户态公开稳定、可由 gcc C17 + glibc/Linux UAPI 直接调用**的 IPC ABI；L3 内核实现细节（如 `pipe_inode_info`、`ipc_namespace`、seccomp/LSM hook）只作为原理说明与探针目标，不直接改动内核策略、不调用未公开符号。
- 机制按「实现并跨进程测试 / 最小纯 C 协议实现 / 能力探针与不适用说明」三级处理，不把无法在当前 WSL2 环境完成的项伪装成通过；统一以 CTest 退出码 77 表示 SKIP 并记录实际 errno。
- 文档 §10 的 Ubuntu 行仅列 20.04（初始 5.4 HWE）代表样本、WSL2 行为按实际 kernel config 判定。当前实际环境为 **Ubuntu 26.04.1 + WSL2 6.18.58.1 + gcc 16 + glibc 2.43**，关键 CONFIG 均开启，但 `unshare(CLONE_NEWIPC)` 受 EPERM 限制、无 Docker、无 `liburing-dev`；这些属于「当前环境适用性限制」，写入 `ubuntu/RESULTS.md`，不直接等同于文档错误。

---

## 3. 对 `docs/Linux-IPC机制调研.md` 的审核发现（L1–L8 已确认全部采纳，待【正式开发】后提交）

> 审核状态（2026-12-25）：用户已确认全部采纳 L1–L8。当前**仍未修改** `docs/Linux-IPC机制调研.md`；收到【正式开发】后按第 11 节以独立文档 commit 修改原文件。

### 3.1 已复核为正确的关键事实（无需改动）

| 文档断言 | 复核结果 |
|---|---|
| 版本轴：epoll 2.6、POSIX MQ 2.6.6 + `CONFIG_POSIX_MQUEUE`、eventfd/signalfd 2.6.22、timerfd 2.6.25、memfd 3.17、io_uring 5.1、pidfd_open 5.3、pidfd_getfd 5.6、PIDFD_NONBLOCK 5.10、PIDFD_THREAD 6.9；删除无依据的「6.5 增强」 | 与 man7 `epoll(7)`/`mq_overview(7)`/`eventfd(2)`/`signalfd(2)`/`timerfd_create(2)`/`memfd_create(2)`/`pidfd_open(2)`/`pidfd_getfd(2)` 一致 |
| epoll §2.2「ET 下多个等待者仅唤醒一个以抑制惊群」 | man7 `epoll(7)` 原文确认 |
| `io_uring` 在 Docker 默认 seccomp 下被拦截（受限而非移除）及 `io_uring_disabled` sysctl | 官方 `docs.docker.com/engine/security/seccomp/` 与内核提交 `76d3ccecfa` 确认 |
| `SCM_RIGHTS` 传递打开文件描述引用、接收 fd 号可不同、能力委托语义 | man7 `unix(7)` 确认 |
| SysV/POSIX MQ 受 IPC namespace 隔离（POSIX MQ 自 2.6.30） | man7 `ipc_namespaces(7)` 确认 |

### 3.2 已确认采纳的修改项（L1–L8）

| 编号 | 位置 | 发现 | 建议修改 | 性质 |
|---|---|---|---|---|
| L1 | G-L-L1-09 图（第 692、710 行）与图预算表（第 1291 行） | `阻塞/唤醒点=无内置阻塞，另配 futef/eventfd` 中 `futef` 为拼写错误 | 改为 `futex/eventfd`（3 处） | 拼写错误/低风险 |
| L2 | §5.1（第 195 行） | `AF_UNIX SOCK_DGRAM` 写为「保留边界但通常不提供跨机器可靠传输」：AF_UNIX 仅本机，谈「跨机器」不适用；man7 `unix(7)` 明确 UNIX 域数据报「always reliable and don't reorder datagrams」（缓冲满时写阻塞/失败） | 改为「保留边界、无连接；Linux 上可靠且不重排，缓冲满时写阻塞或 `EAGAIN`；仅限本机」 | 事实表述错误/中风险 |
| L3 | §9 版本轴（第 280 行） | `2.6.30 附近 \| eventfd EFD_SEMAPHORE \| ⚠️以 man 页面版本字段为准`；man7 `eventfd(2)`（man-pages 6.20）明确 `EFD_SEMAPHORE (since Linux 2.6.30)` | 改为 `2.6.30`，状态 `S ✅`，去掉「附近/待核」 | 口径可收敛/低风险 |
| L4 | 引用 [7]（第 393–394 行） | 使用社区中文镜像 `https://docs.docker.com.tw/engine/security/seccomp/`，与 §14「不用镜像站替代 S 级来源」自相矛盾；官方 `docs.docker.com` 已有对应英文原句 | 改 URL 为 `https://docs.docker.com/engine/security/seccomp/`，引文改为官方英文 "Blocked due to security vulnerabilities that can be exploited to break out of containers."；同理建议 [12] 由 `manpages.ubuntu.com/.../focal/zh_CN/man7/unix.7.html` 改为 `https://man7.org/linux/man-pages/man7/unix.7.html`，[6]/[11] 的 `www.kernel.org/doc/man-pages/online/pages/...` 归一化到 man7 规范域名 | 引用来源规范/低风险 |
| L5 | §14 偏差表第 13 行（第 360 行） | 写「记 man-pages 6.19 版本与访问日期」，但 man7 当前实际为 man-pages 6.20（各页 COLOPHON 为 `man-pages-6.20.tar.gz`，2026-12-13 抓取） | 改为 `man-pages 6.20` 并记录访问日期 2026-12-25 | 版本事实陈旧/低风险 |
| L6 | G-L-L2-03 io_uring SQ/CQ 双环（第 967–968 行） | DOT 边标签写 `入队(拷贝1)`/`出队(拷贝2)`，与同图关键标注「0 次控制面拷贝；数据面按 opcode」直接矛盾；G-L-L2-05（8 字节控制信息）、G-L-L2-06（1 次拷贝 + 目标进程映射）同样沿用通用「拷贝1/拷贝2」标签 | 按机制改写边标签，如 io_uring 用「写 SQE(共享环, 0 拷贝)」/「读 CQE(共享环, 0 拷贝)」，eventfd 用「写 8B/读 8B」，Binder 用「一次事务拷贝」/「映射区读取」 | 图文自相矛盾/中风险 |
| L7 | G-L-L2-01 System V 消息队列（第 867–869 行） | 槽位标签为「优先级层 type=1/type=2」，把 SysV 按 `mtype` 选择误标为优先级层；与 §3.2「SysV 按类型选择、POSIX 按优先级」的显式区分矛盾 | 改为「消息类型 type=1 / type=2」或「类型层」 | 技术表述错误/中风险 |
| L8 | §14 偏差表（第 357 行） | `RAM -backed` 多余空格 | 改为 `RAM-backed` | 排版/低风险 |

### 3.3 当前环境适用性限制（不是文档错误，写入 `ubuntu/RESULTS.md`）

- 当前 WSL2 内核 `6.18.58.1-microsoft-standard-WSL2` 与桌面 Ubuntu 内核 config 不同；已实测关键 CONFIG 全开，但 `unshare(CLONE_NEWIPC)` 返回 `EPERM`（受 seccomp filter / WSL2 未授权命名空间限制），乙型事件 12.1 的隔离效果只能做失败探针与记录，不能伪造成功。
- 当前进程 `Seccomp: 2`，`io_uring_setup` 是否被 filter 拦截需 Phase 1 实测；`io_uring_disabled=0` 且 `CONFIG_IO_URING=y`，若被拦截按乙型 12.2 记录 EPERM 并 SKIP。
- 无 Docker、无 `/dev/binder`、无 `liburing-dev`、无 `dbus-daemon` 依赖：Binder 仅探针；D-Bus 仅做纯 C 线格式与 SASL EXTERNAL 握手最小实现，不链接 `libdbus`；io_uring 仅裸 UAPI。
- `/dev/mqueue` 与 `/dev/shm` 位于 WSL2 VM 内，测试临时目录与 AF_UNIX socket 路径必须放在 `/tmp`（不可放 `/mnt/c` DrvFs）。
- POSIX MQ 上限 `msg_max=10`、`msgsize_max=8192`、`queues_max=256`，SysV `msgmax=8192`、`msgmnb=16384`：所有测试消息尺寸与队列深度须低于上限，不修改系统 sysctl。

---

## 4. 目标、范围与完成定义

### 4.1 总目标

在 `ubuntu/` 建立可重复构建、自动测试、纯 C17、无第三方库的 Linux IPC 实验工程，逐一实现并验证 `docs/Linux-IPC机制调研.md` 中的 IPC 机制，并在 `ubuntu/RESULTS.md` 记录每项机制在当前 Ubuntu 26.04.1 / WSL2 / gcc 16 下的真实行为、errno、限制与适用结论。

### 4.2 纳入范围（详见第 5 章矩阵 M01–M16）

同步原语与文件锁、fd 传递与凭据、共享内存（SysV/POSIX/匿名 mmap/memfd+seals/文件映射）、pipe/FIFO、SysV 消息队列、POSIX MQ 与 `mq_notify`、信号量/eventfd/timerfd、信号与 signalfd、AF_UNIX（三类 socket + socketpair）、AF_INET 回环 TCP/UDP、epoll 统一事件面、pidfd 生命周期、io_uring（裸 syscall，能力门控）、D-Bus 最小纯 C 线格式与 Binder 探针、文件交换与 inotify、IPC namespace/seccomp 策略探针、统一演示与纯 C 合规检查。

### 4.3 明确不做/降级的范围

| 项目 | 处理方式 | 原因 |
|---|---|---|
| 完整 `libdbus`/`dbus-daemon`/`dbus-broker` 集成 | 降级为纯 C 最小 D-Bus wire format 编解码 + SASL EXTERNAL 认证握手自测；系统 daemon 仅只读探针 | README 禁止第三方库；总线守护进程路由/策略属用户态服务而非单一 IPC 端点 |
| Binder 事务实现 | 仅 `/dev/binder` 存在性与能力探针 | Android 专用，当前 WSL2 无设备节点，非通用桌面 ABI |
| 内核态实现、修改内核配置/sysctl/加载模块 | 不执行 | 只做用户态实验，保持环境可回滚 |
| 跨主机通信（非回环的真实网络对端） | 不做；AF_INET 仅 `127.0.0.1` / `::1` 回环 | 无第二主机且网络策略不可控 |
| `io_uring` 高级 opcode 全表（`IORING_OP_MSG_RING`、 multishot、provided buffer 等） | Phase 1 探针探测 `io_uring_setup` 与基础 opcode；不可用时 SKIP 并记录 errno，不按发行版猜版本 | 文档 §6.1/§9 要求逐版本核验，且受 seccomp 限制 |
| C11 `<threads.h>` | 仅 Phase 1 探针，主实现统一使用 pthread + `-pthread` | 与 glibc 2.43 兼容性更可控 |

### 4.4 完成定义（Definition of Done）

- [ ] `ubuntu/` 下仅含纯 C17 源文件（`.c`/`.h`），无 C++ 源文件/库/运行时依赖；`scripts/check-pure-c.sh` 通过。
- [ ] `cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug` 与 `-DCMAKE_BUILD_TYPE=Release` 均构建通过（gcc 16，`-std=c17`）。
- [ ] M01–M16 均有对应实现模块与 CTest 用例（跨进程优先；不适用项/environment-limited 项以退出码 77 SKIP 并记录 errno/原因）。
- [ ] `ctest --test-dir ubuntu/build --output-on-failure` 默认无 FAIL；所有阻塞等待有超时与子进程看门狗，结束后无残留 MQ/shm/sem/SysV IPC 对象、socket/FIFO 文件或子进程。
- [ ] `ubuntu/RESULTS.md` 记录环境快照、逐机制实测结果、errno 与当前 Ubuntu 26.04.1/WSL2 适用结论；`ubuntu/README.md` 记录构建/运行/测试/标签与注意事项。
- [ ] 按已确认的 L1–L8，以独立 commit 修改 `docs/Linux-IPC机制调研.md`（不混入代码提交），并校验 Mermaid/DOT 图块语法与图编号未变。

---

## 5. Linux IPC 机制覆盖矩阵

> 优先级：P0 = 必须实现并跨进程自动测试；P1 = 必须实现并测试，允许因当前环境 SKIP 并记录实际 errno；P2 = 最小纯 C 实现或能力探针，不作强制通过门槛。  
> 测试进程模型：默认双进程（`fork` + `execv("/proc/self/exe")` 以 `--child <role>` 自启动），共享内存同步/简单单元子项允许同进程验证。

| 模块 | 机制/形态（对应文档章节） | 关键 API（计划使用） | 进程/验证方式 | 优先级 | 备注 |
|---|---|---|---|---|---|
| M01 | 跨进程同步原语、futex、文件锁（§1.1/§4.1） | `syscall(SYS_futex, ..., FUTEX_WAIT/FUTEX_WAKE, ...)`+`<stdatomic.h>`、`pthread_mutex/cond`(`PTHREAD_PROCESS_SHARED`)、`fcntl(F_OFD_SETLK)`、`flock` | 双进程：共享映射内 futex 唤醒、process-shared mutex 竞争、OFD 锁在 `dup` 出的 fd 间冲突、`flock` 独立冲突 | P0 | 验证用户态快路径 + 竞争入内核；Linux 上 `flock` 与 `fcntl` 锁互不冲突，须分别断言 |
| M02 | fd 传递与对端凭据（§5.2、G-L-L1-07） | `sendmsg/recvmsg` + `SCM_RIGHTS`/`SCM_CREDENTIALS`、接收端 `SO_PASSCRED`、已连接 socket 的 `SO_PEERCRED`、`FD_CLOEXEC`、`SCM_MAX_FD` | 父子双进程经 AF_UNIX socketpair 传递 memfd/pipe/eventfd；校验接收 fd 号不同、文件偏移量共享、cmsg 缓冲区不足时 `MSG_CTRUNC` 且多余 fd 自动关闭 | P0 | STREAM 上随 fd 至少发送 1 字节真实数据；`SO_PEERCRED` 仅适用于已连接 AF_UNIX，凭据仅作辅助身份 |
| M03 | 共享内存与映射（§3.3、G-L-L1-09） | SysV `shmget/shmat/shmctl(IPC_RMID)`、POSIX `shm_open/ftruncate/mmap/shm_unlink`、匿名 `mmap(MAP_SHARED\|MAP_ANONYMOUS)`、`memfd_create(MFD_CLOEXEC\|MFD_ALLOW_SEALING)`+`fcntl(F_ADD_SEALS, F_SEAL_WRITE\|F_SEAL_SHRINK\|F_SEAL_GROW\|F_SEAL_SEAL)`、`MAP_PRIVATE` COW | 双进程写入确定性模式逐字节校验；seals 冻结后写/增长失败（先 `munmap` 可写映射再封 `F_SEAL_WRITE`）；COW 不回流 | P0 | `memfd_create` ENOSYS 时 SKIP；`F_SEAL_FUTURE_WRITE`（5.1）作扩展探针；仅用 `/dev/shm` 与 `/tmp` |
| M04 | pipe 与 FIFO（§3.1、G-L-L1-01/G-L-L3-02） | `pipe2(O_CLOEXEC\|O_NONBLOCK)`、`mkfifo`、`PIPE_BUF`、`SIGPIPE`/`MSG_NOSIGNAL`、`splice`/`tee` 探针 | 双进程字节流回显（7/1000/262144 字节）、`PIPE_BUF` 内原子写、读端全关 `EPIPE`、写端全关 EOF | P0 | FIFO 路径在私有临时目录；`splice` 为 P2 探针 |
| M05 | System V 消息队列（§3.2、G-L-L2-01） | `ftok`/`IPC_PRIVATE`、`msgget/msgsnd/msgrcv`/`msgctl(IPC_RMID)`、`mtype` 精确与负值升序、`IPC_NOWAIT` | 双进程按 type 选择消息；满队列 `EAGAIN`；显式 `IPC_RMID` 清理 | P0 | 不超过 `msgmax=8192`/`msgmnb=16384` |
| M06 | POSIX 消息队列（§3.2、G-L-L2-02） | `mq_open/mq_send/mq_receive/mq_timedreceive/mq_getattr/mq_notify(SIGEV_SIGNAL)/mq_unlink`、mqd 入 `epoll` | 双进程按优先级收发（prio 0/10/31）、同优先级 FIFO、超时、`mq_notify` 一次性通知（消费后重新注册）、unlink 后引用回收 | P0 | 名称 `/ipc_lab_*`；`msg_max=10`、`msgsize_max=8192`；`/dev/mqueue` 未挂载时 SKIP；`mq_notify` 需以读方式打开 mqd |
| M07 | 信号量与 fd 化计数器（§4.1/§4.3、G-L-L2-05） | SysV `semget/semop(SEM_UNDO)/semctl`、POSIX 命名/无名 `sem_*`（含 `sem_timedwait`）、`eventfd(0/EFD_SEMAPHORE)`、`timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK\|TFD_CLOEXEC)/timerfd_settime(TFD_TIMER_ABSTIME)/read` | 双进程计数等待与唤醒；UNDO 在子进程异常退出后恢复；eventfd 累加/清零/信号量语义；timerfd 到期计数入 epoll | P0 | 检验 `EFD_SEMAPHORE` 每次读 1；POSIX 命名 sem 名 `/ipc_lab_*` 并 `sem_unlink` |
| M08 | 信号与 signalfd（§4.2、G-L-L1-02） | `pthread_sigmask/sigaction/sigqueue/kill`、`signalfd4(SFD_NONBLOCK\|SFD_CLOEXEC)`、`signalfd_siginfo` | 双进程：标准信号不排队 vs 实时信号带值排队；**先阻塞 mask 再创建 signalfd**，读入 epoll 循环 | P0 | 不用 signal 传大数据；`SIGKILL/SIGSTOP` 不可消费；测试内不使用 `SIGALRM` 以避免干扰 |
| M09 | AF_UNIX 套接字（§5.1、G-L-L1-05） | `socketpair`、`bind/connect/listen/accept`、路径名/抽象名(`\0`前缀)、`SOCK_STREAM`/`DGRAM`/`SEQPACKET`、`SO_PEERCRED`、`SO_PASSCRED` | 双进程：STREAM 帧回显、DGRAM 边界与可靠性、SEQPACKET 保序边界、抽象名与路径名权限隔离 | P0 | 路径在私有 `mkdtemp` 目录、bind 前 `unlink` 陈旧路径；`sun_path` 上限约 108 字节；抽象名无文件权限位，依赖 `SO_PEERCRED` |
| M10 | AF_INET 回环 TCP/UDP（§5.3、G-L-L1-06） | `socket(AF_INET/AF_INET6)`、`bind(127.0.0.1/::1, 0)`、`SO_REUSEADDR`、TCP framing、UDP 数据报 | 双进程回环：TCP 多帧长度前缀回显、UDP 边界与超长 `EMSGSIZE`；IPv6 不可用时 SKIP 该项 | P1 | 不做跨主机；仅回环 |
| M11 | epoll 统一事件面（§2.2、G-L-L3-03） | `epoll_create1/epoll_ctl/epoll_wait`、LT/ET/`EPOLLONESHOT`、`EPOLLHUP/ERR/RDHUP` | 单事件循环同时汇合 pipe + eventfd + AF_UNIX + signalfd + timerfd + POSIX mqd；非阻塞循环读到 `EAGAIN`；ET 与 ONESHOT 行为对照 | P0 | 验证「统一就绪语义而非消息语义」 |
| M12 | pidfd 生命周期与防 PID 重用（§4.3、G-L-L1-10） | `syscall(SYS_pidfd_open/pidfd_send_signal/pidfd_getfd)`、`poll(pidfd)`、`PIDFD_NONBLOCK`、`waitpid` | 父进程 pidfd_open 子进程 → 子进程退出后 poll 返回 `EPOLLIN` → pidfd_send_signal → 对照 kill；pidfd_getfd 跨进程取 fd（受 `PTRACE_MODE_ATTACH_REALCREDS`/Yama 约束，失败记录 errno） | P1 | ENOSYS/EPERM 时 SKIP 并记录；按 5.1/5.3/5.6/5.10 能力分档 |
| M13 | io_uring（§6、G-L-L2-03/G-L-L3-05） | `<linux/io_uring.h>` + `syscall(__NR_io_uring_setup/enter/register)`；先 `IORING_OP_NOP` 探针，再 `IORING_OP_READV/WRITEV` 经 pipe 或 AF_UNIX；`IORING_FEAT_SINGLE_MMAP`/`IORING_FEAT_SQPOLL_NONFIXED` 运行时探测 | Phase 1 探针先行；可用时双进程经共享 ring 提交/收割；记录 seccomp `EPERM` 与 `io_uring_disabled` | P1 | 默认 `flags=0`（中断驱动）；`IORING_SETUP_SQPOLL` 仅 5.13+ 可无特权且作可选扩展；排除 `IORING_SETUP_IOPOLL`（仅 `O_DIRECT` 存储）；被拦截即 SKIP 77（乙型 12.2），不伪造通过 |
| M14 | D-Bus 线格式 + Binder 探针（§7、G-L-L2-04/G-L-L2-06） | 纯 C 实现 D-Bus SASL `EXTERNAL` 握手（`AUTH EXTERNAL <hex-uid>\r\n` / `OK <guid>\r\n` / `BEGIN\r\n`）+ 16 字节固定头与 8 字节对齐的 wire format 编解码（basic/string/array）；`/dev/binder` 存在性与 `ioctl` 探针 | 双进程 socketpair 上最小方法调用/回复/信号自测（进程间自研端点，不接入系统 daemon）；Binder 仅能力探测 | P2 | 不链接 `libdbus`；协议版本固定 1、小端 `l`；Binder 无设备则 SKIP 说明 |
| M15 | L0 文件锁与共享字节载体辅助（§1.1/§13） | 临时文件 + `fcntl(F_OFD_SETLK)`/`flock` + `inotify_init1/inotify_add_watch`、`O_TMPFILE` 探针、`renameat2` 原子替换 | 双进程文件交换 + inotify 事件接收；`O_TMPFILE` 不支持时 SKIP | P1 | 文档 §1.1 明确普通文件/pty/procfs「不属于专门 IPC」，故本项定位为 L0 共享字节载体协调与对照实验，不冒充专门 IPC 机制；临时目录统一 `/tmp/ipc-lab-*` |
| M16 | 策略与乙型事件探针（§8/§12） | `unshare(CLONE_NEWIPC)`、`/proc/config.gz`、`/proc/sys/fs/mqueue/*`、`/proc/sys/kernel/io_uring_disabled`、`/proc/self/status` Seccomp 字段、`getrlimit(RLIMIT_MSGQUEUE)`、`sysconf(_SC_MQ_PRIO_MAX)` | 只读探针 + 受控失败探针，输出结构化结果到测试日志 | P2 | 乙型 12.1（IPC namespace 隔离）与 12.2（io_uring 禁用）在当前环境预期受 EPERM 限制，如实记录 |

### 5.1 Phase 1 API 可行性前置校验清单（全部纳入 `test_toolchain_spike`）

| 探针 | 预期结果 | 若失败的处理 |
|---|---|---|
| `__STDC_VERSION__ == 201710L`、`gcc` 版本、`_GNU_SOURCE` 下全部头文件编译 | PASS | 阻断 Phase 1，修正编译定义 |
| `syscall(SYS_memfd_create, "ipc_lab_probe", MFD_CLOEXEC\|MFD_ALLOW_SEALING)` + `F_ADD_SEALS` | PASS（内核 3.17+） | ENOSYS → M03 memfd 子项 SKIP |
| `syscall(SYS_pidfd_open, getpid(), 0)` | PASS（内核 5.3+） | ENOSYS/EPERM → M12 SKIP |
| `syscall(SYS_io_uring_setup, 8, &params)` | 实测记录（可能 `EPERM`） | ENOSYS/EPERM/EACCES → M13 SKIP 77，写入 `RESULTS.md` |
| `unshare(CLONE_NEWIPC)`（在独立子进程中调用，不影响主进程） | 实测记录（当前预期 `EPERM`） | EPERM → M16 乙型 12.1 记录并 SKIP |
| `mq_open("/ipc_lab_probe", O_CREAT\|O_EXCL\|O_RDWR, 0600, NULL)` + `mq_unlink` | PASS | ENOSYS/EPERM → M06 SKIP |
| `stat("/dev/mqueue")`、`stat("/dev/shm")`、`getrlimit(RLIMIT_MSGQUEUE)`、`sysconf(_SC_MQ_PRIO_MAX)` | 记录数值 | 仅记录，不阻断 |
| `fork` + `execv("/proc/self/exe")` + `PR_SET_PDEATHSIG` 夹具 | PASS | 阻断 Phase 1，修正夹具 |
| `SO_PASSCRED`/`SCM_RIGHTS` 最小往返、`SOCK_SEQPACKET` 创建 | PASS | 失败则复核内核配置并按 errno 记录 |

### 5.2 调研文档 §1.2 机制总表 → 覆盖矩阵映射（24 行全覆盖）

| 文档 §1.2 机制 | 映射模块 | 处理方式 |
|---|---|---|
| pipe、FIFO | M04 | 实现 + 跨进程测试（`splice`/`tee` 为 P2 探针） |
| signal | M08 | 实现 + 跨进程测试 |
| SysV msg | M05 | 实现 + 跨进程测试 |
| SysV sem | M07 | 实现 + 跨进程测试（含 SEM_UNDO） |
| SysV shm | M03 | 实现 + 跨进程测试 |
| POSIX mq | M06 | 实现 + 跨进程测试（含 `mq_notify`） |
| POSIX sem | M07 | 实现 + 跨进程测试 |
| POSIX shm、`mmap/shmem` | M03 | 实现 + 跨进程测试 |
| memfd | M02/M03 | 实现 + `SCM_RIGHTS` 传递 + seals |
| AF_UNIX STREAM / DGRAM / SEQPACKET | M09/M02 | 实现 + 跨进程测试 |
| AF_INET TCP/UDP | M10 | 实现 + 回环测试 |
| SCM_RIGHTS、SCM_CREDENTIALS | M02 | 实现 + 跨进程测试 |
| eventfd、signalfd、timerfd | M07/M08/M11 | 实现 + epoll 汇合 |
| pidfd、epoll | M12/M11 | 实现 + 跨进程测试 |
| futex（跨进程） | M01 | 实现 + 跨进程测试 |
| io_uring | M13 | 裸 UAPI 探针 + 可用时最小 ring 收发 |
| D-Bus | M14 | 纯 C 最小线格式与 SASL 自测 |
| Binder | M14/M16 | 能力探针（WSL2 无 `/dev/binder`） |
| 命名空间/LSM/seccomp/capability 策略面 | M16 | 只读与受控失败探针（文档 §8、§12） |
| 普通文件、pty、procfs（文档 §1.1 明示非专门 IPC） | M01/M15 | L0 文件锁与共享字节载体对照实验 |

---

## 6. 工程目录与构建设计

### 6.1 计划目录结构

```text
ubuntu/
  PLAN.md                       # 最终确认并正式开发后落盘的实施基线
  CMakeLists.txt                # LANGUAGES C, C17, gcc, CTest；构建目录 ubuntu/build/
  CMakePresets.json             # Debug / Release 两套预设（可选）
  cmake/
    compiler_checks.cmake       # gcc C17 标志、_GNU_SOURCE、禁止 CXX
    probes.cmake                # 配置期可选能力探测（仅记录，不改变构建成败）
  include/ipc_lab/
    common.h                    # 基础宏、唯一名生成、超时常量
    error.h                     # errno 格式化与错误码输出
    test.h                      # 自建轻量 C 测试框架接口
    harness.h                   # fork/exec 双进程夹具、看门狗、临时目录清理
    probes.h                    # 环境能力探针接口
    sync_primitives.h  fd_passing.h   shared_memory.h  pipes.h
    sysv_msg.h         posix_mq.h     semaphores.h     signals.h
    unix_sockets.h     inet_sockets.h epoll_events.h   pidfd.h
    io_uring_ipc.h     dbus_wire.h    file_ipc.h
  src/
    common/{common.c,error.c,test.c,harness.c,probes.c}
    ipc/{sync_primitives.c,fd_passing.c,shared_memory.c,pipes.c,sysv_msg.c,
         posix_mq.c,semaphores.c,signals.c,unix_sockets.c,inet_sockets.c,
         epoll_events.c,pidfd.c,io_uring_ipc.c,dbus_wire.c,file_ipc.c}
  apps/ipc_demo.c               # 统一角色化演示：--mechanism <name> --role <parent|child>
  tests/
    test_common.c               # C17 标准、工具函数、error 格式化
    test_toolchain_spike.c      # Phase 1 内核/API 可行性闸门
    test_sync_primitives.c  test_fd_passing.c     test_shared_memory.c
    test_pipes.c            test_sysv_msg.c       test_posix_mq.c
    test_semaphores.c       test_signals.c        test_unix_sockets.c
    test_inet_sockets.c     test_epoll_events.c   test_pidfd.c
    test_io_uring.c         test_dbus_wire.c      test_file_ipc.c
    test_probes.c
  scripts/
    check-pure-c.sh             # 纯 C17 / 无第三方依赖合规扫描
    run-all.sh                  # 配置/构建/CTest 一键入口
  README.md                     # 正式开发后补充：构建/测试/标签/注意事项
  RESULTS.md                    # 正式开发后输出：环境快照与逐机制实测结果
```

> 说明：`tests/test_*.c` 各自编译为独立测试可执行文件并注册到 CTest；每个测试以 `--child <role>` 自启动完成双进程场景；`apps/ipc_demo.c` 编为单一 `ipc_demo`。

### 6.2 构建与语言规则

- 只声明 `LANGUAGES C`，不调用 `enable_language(CXX)`；所有源文件 UTF-8 + LF（遵守 `.editorconfig`；注意 `.editorconfig` 中 `intent_size` 为既有拼写，不在本计划内改动）。
- gcc 标志：`-std=c17 -Wall -Wextra -Wpedantic -Wformat=2 -Wshadow -pthread`；定义 `_GNU_SOURCE`；不定义 C++ 宏、不链接 C++ 运行库。
- 配置/构建/测试命令：
  - `cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug`
  - `cmake --build ubuntu/build -j`
  - `ctest --test-dir ubuntu/build --output-on-failure`
  - Release：`cmake -S ubuntu -B ubuntu/build-release -DCMAKE_BUILD_TYPE=Release`（亦被 `.gitignore` 的 `build-*/` 覆盖）
- `ipc_lab_add_test()` 函数统一设置 `SKIP_RETURN_CODE 77`、`TIMEOUT`（默认 60s）、标签与可选的 `RUN_SERIAL TRUE`；`check_pure_c` 固定注册到 CTest。

---

## 7. 公共基础设计（纯 C）

### 7.1 测试框架

自建 `test.h` + `test.c`，无第三方依赖：`IPC_TEST_RUN`、`IPC_ASSERT`、`IPC_ASSERT_MSG`、`IPC_ASSERT_ERRNO(expr, expected)`、`IPC_SKIP(reason_fmt, ...)`；输出 `[PASS]/[FAIL]/[SKIP]` 与文件行号、errno 字符串。退出码：全通过 0；任一失败 1；纯跳过 77（CTest `SKIP_RETURN_CODE`）；混合 pass+skip 返回 0 并汇总 skip 原因。不使用 `setjmp/longjmp` 掩盖清理，统一 `goto cleanup` 单出口。

### 7.2 双进程测试夹具

- `harness_spawn_child(const char *role, const char *const *extra_args, int inherit_fd, int timeout_ms)`：`fork()` 后子进程**仅调用异步信号安全函数**直到 `execv("/proc/self/exe", ...)`（`--child <role> ...`），失败路径用 `_exit(127)`，不在子进程内调用 `printf`/`malloc`/测试框架宏；若父进程使用 pthread，子进程不得触碰任何用户态锁。
- 防孤儿：`prctl(PR_SET_PDEATHSIG, SIGKILL)` 之后立即比较 `getppid()` 与 fork 前记录的父 PID，若父已退出则子进程 `_exit(128)`，消除 `prctl` 与父进程退出之间的竞态。
- 进程组与超时：子进程 `setpgid(0, 0)`、父进程同时 `setpgid(pid, pid)`（忽略 `EACCES`，即子进程已 exec）；父进程以 `clock_gettime(CLOCK_MONOTONIC)` 单调截止期 + `waitpid(pid, &st, WNOHANG)` + 短 `nanosleep` 轮询实现有界等待（**不使用 `alarm()`/`SIGALRM`**，避免与 M08 信号测试互相干扰），处理 `EINTR`；超时或失败时 `kill(-pid, SIGKILL)` 兜底并 `waitpid` 回收，避免僵尸与挂死。
- fd 继承：除计划传递的 `inherit_fd` 外，所有 fd 创建时统一加 `O_CLOEXEC`/`SOCK_CLOEXEC`（`pipe2`/`accept4`/`signalfd4`/`timerfd_create`），仅对 `inherit_fd` 清除 `FD_CLOEXEC` 并通过 argv 传 fd 号；子进程 exec 后立即按 argv 校验该 fd 可用。
- 唯一命名：`ipc_lab_<module>_<pid>_<counter>`（总长度控制在 96 字节内，满足 POSIX MQ `NAME_MAX`、AF_UNIX `sun_path` 约 108 字节与 `/dev/shm` 名称限制）；临时目录 `mkdtemp("/tmp/ipc-lab-XXXXXX")`；TCP/UDP 绑定端口 0。

### 7.3 清理与副作用边界

- 对应内核对象显式释放：`mq_unlink`、`shm_unlink`、`msgctl(IPC_RMID)`、`semctl(IPC_RMID)`、`shmctl(IPC_RMID)`、`close()`；路径类 `unlink()` 后 `rmdir()` 临时目录。
- 不修改系统级配置：不改 `/proc/sys/*`、不挂载/卸载文件系统、不加载内核模块、不启用/关闭 io_uring；测试写路径仅限 `/tmp/ipc-lab-*`、`/dev/shm/ipc_lab_*`、`/dev/mqueue/ipc_lab_*` 及带唯一名的 SysV IPC 对象；默认全部在 cleanup 删除，`IPC_LAB_KEEP_TEMP=1` 时保留临时文件便于排障。
- 测试结束由 `scripts/run-all.sh` 做一次残留扫描（`/tmp/ipc-lab-*`、`/dev/shm/ipc_lab_*`、`/dev/mqueue/ipc_lab_*`、`ipcs` 输出），发现残留即在结果中标记，不静默忽略。

### 7.4 统一错误与日志

`error.c` 提供 `ipc_format_errno(int)`、`ipc_last_error_string()`；日志带机制 ID 与角色前缀（`PARENT`/`CHILD`），UTF-8 输出；`RESULTS.md` 固定记录 OS/内核/编译器/CMake/glibc 版本与关键 sysctl 值，便于对照调研文档。

---

## 8. 分阶段实施计划

| 阶段 | 内容 | 产出与验收 |
|---|---|---|
| Phase 0 | 规划与环境核验（已完成）：读 README 与 Linux 调研文档、实测工具链/内核配置、审核文档 L1–L8、三轮复审迭代计划 | 本计划 v1.3；**不编码、不改文档** |
| Phase 1 | 构建骨架 + 工具链/API 可行性闸门：`CMakeLists.txt`、`compiler_checks.cmake`、公共库、`test_common`、`test_toolchain_spike`、`check-pure-c.sh` | 验证 `-std=c17`/`__STDC_VERSION__`、头文件与裸 syscall（`memfd_create`/`pidfd_open`/`io_uring_setup`/`unshare`）、POSIX MQ 上限、fork/exec 夹具；Debug/Release 通过 |
| Phase 2 | 基础 fd 与经典数据面：M01 同步原语、M02 fd 传递与凭据、M03 共享内存（含 memfd+seals）、M04 pipe/FIFO | 4 个测试 exe + 对应静态库，跨进程通过 |
| Phase 3 | 队列与通知面：M05 SysV msg、M06 POSIX MQ、M07 信号量/eventfd/timerfd、M08 signal/signalfd | 4 个测试 exe，背压/优先级/通知/UNDO 语义验证 |
| Phase 4 | 套接字与统一事件面：M09 AF_UNIX、M10 AF_INET 回环、M11 epoll、M12 pidfd | 4 个测试 exe，多 fd 汇合与非阻塞 EAGAIN 验证 |
| Phase 5 | 现代/结构化与策略探针：M13 io_uring、M14 D-Bus 线格式/Binder 探针、M15 文件/inotify、M16 策略乙型探针 | 4 个测试 exe；能力不足项 SKIP 77 并记录 errno |
| Phase 6 | 统一演示、测试加固、结果文档与文档修正 | `apps/ipc_demo.c`、`ubuntu/README.md`、`ubuntu/RESULTS.md`；按用户审核结论以独立 commit 修改 `docs/Linux-IPC机制调研.md` |

---

## 9. 测试、标签与验收矩阵

### 9.1 CTest 组织

- 标签：`ipc`（全部）、`unit`（纯函数）、`cross-process`（双进程）、`signal`、`socket`、`event-loop`、`probe`（能力探测）、`legacy`（SysV/Binder 兼容）、`modern`（pidfd/io_uring/memfd）；`check_pure_c` 标为 `unit`。
- 每个测试 `TIMEOUT 60s`（探针/need-wait 可 90s），`SKIP_RETURN_CODE 77`；涉及全局命名对象（SysV/POSIX MQ）的测试设 `RUN_SERIAL TRUE` 避免相互干扰。
- 默认运行 `ctest --test-dir ubuntu/build --output-on-failure`；可按标签筛选 `-L probe` / `-LE probe`。

### 9.2 Phase 1 闸门判定（Go / No-Go）

| 判定条件 | 通过标准 | 未通过时的动作 |
|---|---|---|
| 构建与语言 | Debug + Release 均构建通过；`test_common` 断言 `__STDC_VERSION__ == 201710L`；`check_pure_c` 通过 | 修正 CMake/编译定义后再进入 Phase 2，不绕过 |
| 夹具 | `fork` + `execv("/proc/self/exe")` + 超时兜底 + `SCM_RIGHTS` 最小往返通过 | 修正 `harness.c`，不进入后续跨进程测试 |
| 内核能力 | 按第 5.1 节逐项记录 PASS / errno；`io_uring`/`unshare` 即使 EPERM 也算「闸门通过（已准确记录）」 | 仅当探测本身崩溃、挂死或 errno 无法解释时阻断 |
| 可移植性 | `mq_*` 在 `-pthread` 下链接成功且不依赖 `-lrt`；`_GNU_SOURCE` 覆盖全部头文件 | 调整链接/宏定义后重测 |

### 9.3 环境门控（自动 SKIP 规则）

| 条件 | 检测方法 | 受影响行为 |
|---|---|---|
| `/dev/mqueue` 未挂载或 `mq_open` 返回 `ENOSYS/EPERM` | `stat("/dev/mqueue")` + 实际调用 | M06 POSIX MQ → SKIP 77 |
| `memfd_create` 返回 `ENOSYS` | `syscall(SYS_memfd_create, ...)` | M03 memfd 子项 → SKIP |
| `pidfd_open` 返回 `ENOSYS/EPERM` | `syscall(SYS_pidfd_open, ...)` | M12 → SKIP |
| `io_uring_setup` 返回 `ENOSYS/EPERM/EACCES` | `syscall(SYS_io_uring_setup, ...)` | M13 → SKIP 77，记录 errno 与 `io_uring_disabled`（乙型 12.2） |
| `unshare(CLONE_NEWIPC)` 返回 `EPERM` | `syscall(SYS_unshare, CLONE_NEWIPC)` | M16 乙型 12.1 → SKIP 77，记录 EPERM |
| IPv6 `::1` 不可用 | `socket(AF_INET6, ...)` | M10 IPv6 子项 SKIP，IPv4 仍通过 |
| `/dev/binder` 不存在 | `stat("/dev/binder")` | M14 Binder 探针 SKIP 说明 |
| `AF_ALG`/`AF_VSOCK` 等受限地址族 | 只读探针 | 仅记录，不纳入断言 |

### 9.4 结果记录约定（`ubuntu/RESULTS.md` 与 `scripts/run-all.sh`）

- `scripts/run-all.sh` 依次执行：配置 `ubuntu/build`（Debug）→ 构建 → `ctest --test-dir ubuntu/build --output-on-failure` → 残留扫描，并可选执行 Release 构建；输出机器可读摘要（每个用例 `NAME / PASS|FAIL|SKIP / errno / 备注`）。
- `ubuntu/RESULTS.md` 固定包含：① 环境快照（OS/内核/编译器/CMake/glibc/关键 CONFIG/sysctl/seccomp）；② 第 5.1 节探针表实测值；③ M01–M16 逐机制结果表（断言项、实测 errno、PASS/SKIP 原因）；④ 乙型事件 12.1/12.2 的实际表现；⑤ 已接受文档修正 L1–L8 列表与复核日期；⑥ 与调研文档的偏差/限制清单。
- 任何 SKIP 必须附带具体 errno 或缺失条件（如 `EPERM`、`ENOSYS`、`/dev/binder 不存在`），不允许只写「不支持」。

---

## 10. 风险、前置验证与回退方案

| 风险 | 影响 | 缓解/回退 |
|---|---|---|
| WSL2 seccomp filter 拦截 `io_uring_setup` 或 `unshare` | M13/M16 无法验证成功路径 | Phase 1 先行探针；按乙型 12.2/12.1 记录 errno 并 SKIP 77，绝不改 seccomp 或伪装通过 |
| POSIX MQ 上限过低（10 条/8192 字节/256 队列） | 背压/大消息测试失败 | 测试参数低于上限（如 3 条/1024 字节）；不写 `/proc/sys/fs/mqueue/*` |
| SysV `msgmax=8192`/`msgmnb=16384` 限制 | 大消息测试失败 | 测试消息 ≤ 4096 字节，队列总字节 ≤ 16384；用 `IPC_NOWAIT` 验证背压 |
| glibc 2.43 中 `-lrt`/`-lpthread` 为空兼容桩 | 误加 `-lrt` 造成可移植性错觉 | 统一 `-pthread`；Phase 1 实测 `mq_*` 无需 `-lrt` |
| `CMAKE_C_EXTENSIONS OFF` 下头文件声明缺失 | 编译失败 | 全局 `-D_GNU_SOURCE`；Phase 1 用 `test_toolchain_spike` 覆盖全部头文件 |
| 子进程阻塞导致测试挂死 | CTest 超时 | `PR_SET_PDEATHSIG` + 进程组 kill + waitpid 超时 + CTest TIMEOUT 三层兜底 |
| 抽象 AF_UNIX 名或 `/dev/shm` 残留 | 污染环境与后续运行 | 唯一命名 + cleanup 单出口；结束检查 `/dev/shm`、`/dev/mqueue`、临时目录无 `ipc_lab_*` 残留 |
| L1–L8 文档修正引入排版或图渲染回归 | 影响原调研文档可读性 | 仅改已确认条目；改后校验 Mermaid/DOT 语法、图编号与图预算表条目一致性，并单独提交文档 commit |

---

## 11. 对原调研文档的修改流程

1. 用户已于 2026-12-25 审核并确认全部采纳 L1–L8（见第 3.2 节）；当前**未修改** `docs/Linux-IPC机制调研.md`。
2. 收到【正式开发】后，按第 3.2 节以**首个独立文档 commit** 提交（例如 `docs(linux): 修正 Linux IPC 调研引用与表述`），不擅自扩大修改范围。
3. 修改前再次复核对应官方 man7/Docker 页面并记录复核日期（2026-12-25 已初步核验）。
4. `ubuntu/RESULTS.md` 记录已接受的修改编号 L1–L8 与当前环境适用性限制；代码提交与文档修正提交分离。

---

## 12. 已确认决策记录（2026-12-25，v1.0；R1–R3 复审未改变决策）

1. **文档修正项 L1–L8**：全部采纳；正式开发后以独立文档 commit 修改 `docs/Linux-IPC机制调研.md`，含拼写/排版（L1/L8）、`AF_UNIX SOCK_DGRAM` 表述（L2）、`EFD_SEMAPHORE` 版本（L3）、引用归一化（L4）、man-pages 6.20 版本（L5）、图边标签与 5 要素一致（L6）、SysV 类型层（L7）。
2. **计划落盘**：正式开发时按 `win/PLAN.md` 惯例落盘为 `ubuntu/PLAN.md` 并随首批提交进入仓库；本轮仅维护计划，不创建 `ubuntu/` 目录。
3. **M13/M14 深度**：采用「探针 + 最小纯 C 实现」——io_uring 用裸 UAPI 做能力探针，可用则完成双进程 ring 收发，被 seccomp 拦截即 SKIP 77 并记录 errno；D-Bus 做纯 C 最小线格式编解码与 SASL EXTERNAL 握手自测，Binder 仅做能力探针；不链接 `libdbus`/`liburing` 等第三方库。
4. **正式开发门控**：本计划已确认但仍未开始编码；必须等待用户明确发送【正式开发】指令后，才创建 `ubuntu/CMakeLists.txt`、源码、测试与脚本并修改调研文档；在此之前只复审、修改、补充计划。

---

## 13. 三轮复审记录（2026-12-25）

| 轮次 | 复审焦点 | 修正与补充 |
|---|---|---|
| R1（v1.1） | API/系统调用精度：对照本机 `<linux/io_uring.h>` 与 man7 `io_uring_setup(2)`/`unix(7)`/`eventfd(2)`/`mq_overview(7)` | 固化 gcc 编译器闸门；细化 memfd sealing 顺序、`SO_PASSCRED` 与 `SO_PEERCRED` 适用范围、`mq_notify` 一次性语义、`signalfd` 掩码前置、`pidfd_getfd` 权限、io_uring `SQPOLL`/`IOPOLL` 版本与特权窗口；新增 §5.1 Phase 1 探针清单 |
| R2（v1.2） | 工程/测试可靠性：对照 `origin/win:win/PLAN.md` 的双进程与清理范式 | 补充 `fork` 后异步信号安全、`PR_SET_PDEATHSIG` 竞态检查、`setpgid` 双端调用、单调时钟超时替代 `alarm()`、`O_CLOEXEC` 策略；新增 §9.2 Phase 1 Go/No-Go 闸门与 §9.4 结果记录约定、残留扫描 |
| R3（v1.3） | 覆盖完整性/规格一致性：逐行核对文档 §1.2 与 README 约束 | 新增 §5.2 机制总表 24 行全覆盖映射；明确 M15 为 L0 共享字节载体辅助（符合文档 §1.1 边界）；清理已确认决策后的陈旧表述；补充 L1–L8 修正后的图语法与编号校验风险 |

---

## 14. 新会话执行入口与端到端验收清单

> 本节使本计划完全自包含：新会话只需按下述顺序执行，无需本会话历史。

### 14.1 执行顺序

| 步骤 | 动作 | 关键命令 / 判据 |
|---|---|---|
| S0 | 确认分支 `ubuntu`、工作区干净；运行 §1.2 环境复验命令；读取本文件、`README.md`、`docs/Linux-IPC机制调研.md` | 环境与 §1 一致（不一致先更新本计划环境表与 `RESULTS.md`，不改系统配置） |
| S1 | 将本文件自包含原文落盘为 `ubuntu/PLAN.md`（建立 `ubuntu/` 目录），作为仓库内实施基线 | `mkdir -p ubuntu && cp <本计划绝对路径> ubuntu/PLAN.md` |
| S2 | **独立文档 commit**：按 §3.2 L1–L8 修改 `docs/Linux-IPC机制调研.md`（改前复核官方页面，改后校验 Mermaid/DOT 语法与图编号） | `git diff --stat docs/Linux-IPC机制调研.md` 仅含 L1–L8；单独提交，不混入代码 |
| S3 | Phase 1：按 §6.1 建 CMake 骨架、公共库、`test_common`、`test_toolchain_spike`、`check-pure-c.sh`；按 §5.1 逐项探针 | 满足 §9.2 Go/No-Go 闸门（Debug + Release 构建通过、`__STDC_VERSION__==201710L`、纯 C 检查通过） |
| S4 | Phase 2–5：按 §5 矩阵逐模块实现 M01–M16，每个模块一个静态库 + 独立测试 exe + `CTest` 注册；按 §7 复用测试框架与双进程夹具 | 每个模块跨进程测试通过或因环境门控 SKIP 77 并记录 errno；参数遵守 §3.3/§10 上限 |
| S5 | Phase 6：实现 `apps/ipc_demo.c`、`ubuntu/README.md`、`ubuntu/RESULTS.md`（按 §9.4 结构填写） | 所有机制有结果行，所有 SKIP 附 errno 或缺失条件 |
| S6 | 端到端验证（§14.2）与残留扫描 | 默认 `ctest` 无 FAIL；无残留对象/文件/子进程 |
| S7 | 提交组织（不 push，除非用户要求） | 建议 commit 拆分：`docs(linux)`、`build(ubuntu)`、各 Phase 实现、`docs(ubuntu): RESULTS/README` |

### 14.2 端到端验证命令

```bash
# 配置与构建（默认构建目录：ubuntu/build/）
cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ubuntu/build -j
ctest --test-dir ubuntu/build --output-on-failure

# Release 验证（可选独立目录）
cmake -S ubuntu -B ubuntu/build-release -DCMAKE_BUILD_TYPE=Release
cmake --build ubuntu/build-release -j
ctest --test-dir ubuntu/build-release --output-on-failure

# 按标签运行
ctest --test-dir ubuntu/build -L probe --output-on-failure
ctest --test-dir ubuntu/build -LE probe --output-on-failure

# 一键脚本与残留扫描
bash ubuntu/scripts/run-all.sh
bash ubuntu/scripts/check-pure-c.sh
ls -la /tmp/ipc-lab-* /dev/shm/ipc_lab_* /dev/mqueue/ipc_lab_* 2>/dev/null || true
ipcs -a
```

通过标准：`ctest` 默认 0 FAIL；`check_pure_c` PASS；Debug/Release 均通过；无 `ipc_lab_*` / `ipc-lab-*` 残留；`ubuntu/RESULTS.md` 中每条 SKIP 均有 errno 或明确缺失条件。

### 14.3 不得越界的清单

- 不修改 `docs/Windows-IPC机制调研.md`、`docs/macOS-IPC机制调研.md`、`docs/三大系统IPC原理对比专题报告.md`、`docs/IPC术语中英文对照表.md`、`README.md` 及根配置文件。
- 不创建 `win/`、`macos/` 或切换到其他分支；不合并 `origin/win`。
- 不修改 `/proc/sys/*`、不挂载/卸载、不安装系统包、不加载内核模块、不改 seccomp/LSM 策略。
- 不在 `ubuntu/` 下引入 `.cpp/.cc/.cxx/.hpp/.hh` 或任何第三方库/头文件/导入库。

---

## 15. 补充开发测试任务（S8，2026-12-25 追加，决策已确认：全部执行）

背景：M01–M16 与 Phase 1–6 已完成并通过 §14.2 验收（Debug/Release 0 FAIL、check-pure-c PASS、无残留）。本节追加五组补充测试与质量工程任务，沿用既有框架约定：纯 C17、SKIP 77 记录实际 errno、所有阻塞等待有界、cleanup 单出口、不修改系统配置、不引入第三方库。

### 15.1 S8-1 边界与错误注入（tests/test_edge_cases.c，默认注册）

| 用例 | 设计 | 断言 |
|---|---|---|
| fd 耗尽 | 子进程内 `setrlimit(RLIMIT_NOFILE, {16, hard})` 后循环 `pipe2` 至失败（仅作用于测试自身进程，不触系统配置） | 失败 errno == `EMFILE`，且此前成功打开 ≥4 对 |
| POSIX MQ 配额 | `RUN_SERIAL`；先清理 `/dev/mqueue/ipc_lab_*` 残留，再 `mq_open(O_CREAT\|O_EXCL)` 逐个占满系统上限（本机 `queues_max=256`），全部句柄保留 | 失败 errno ∈ {`ENOSPC`, `EMFILE`}，记录实际值与成功数；结束逐个 `mq_close` + `mq_unlink` |
| SysV 配额有界探测 | 读 `/proc/sys/kernel/msgmni` 与 `/proc/sys/kernel/sem`（第 4 字段 semmni），有界填充 cap = min(上限, 4096)；`msgget`/`semget(IPC_PRIVATE)` | 失败则 errno ∈ {`ENOSPC`, `ENOMEM`}；达 cap 未失败则记 NOTE 通过（不伪造失败）；结束逐一 `IPC_RMID` |
| 名称边界 | 直接构造内核路径：`sun_path` 填 108 字符（addrlen=111>110）bind；抽象名 108 字符 bind；`mq_open` 300 字符名；`shm_open` 300 字符名 | 前两者 errno ∈ {`EINVAL`, `ENAMETOOLONG`}；后两者 == `ENAMETOOLONG` |
| 短读/部分读 | STREAM socketpair 写 100B 后 `recv(buf,40)` 显式取部分；pipe 同型 | 首次读 == 40，`ipc_lab_read_exact` 补齐 60B，字节序校验一致 |

CTest 条目：`test_edge_cases`（默认 case）、`test_edge_cases_mq_quota --case mq_quota`、`test_edge_cases_sysv_quota --case sysv_quota`（后两者 `RUN_SERIAL`，标签 `ipc;boundary`）。

### 15.2 S8-2 机制组合（tests/test_combo.c，默认注册）

| 用例 | 设计 |
|---|---|
| combo_shm（M02+M03） | 父进程 memfd 写 seed A → `SCM_RIGHTS` 传子进程 → 子进程 mmap 校验 A、回写 seed B、确认 ack → 父进程读自有映射 == B → 解映射后 `F_ADD_SEALS(WRITE\|SHRINK\|GROW\|SEAL)` → `PROT_WRITE` mmap 断言 `EACCES`、`PROT_READ` 校验通过 |
| combo_getfd（M12+M02） | 子进程 `memfd_create` 写 'G' 并经报告 pipe 上报 fd 号 → 父进程 `pidfd_open` + `pidfd_getfd` → 将取回 fd 再经 `SCM_RIGHTS` 回传子进程 → 子进程读 1 字节 == 'G'、发 ack → 父进程放行 'g'、`poll(pidfd)` 退出可读、`ESRCH` 双重校验；`pidfd_getfd` 受策略限制（`EPERM`/`EACCES`）时整用例 SKIP 77 并记录 errno |
| combo_epoll_uring（M11+M13） | fork 共享环子进程 `WRITEV` 写 pipe → 父进程 epoll 等 pipe 读端 `EPOLLIN`（2s 超时）→ uring `READV` 收割校验 9 字节载荷；子进程自收割 `WRITEV` CQE |
| combo_multiproducer（M11） | 单 epoll 汇聚 3 个 execv 子进程写者（各 4×64B 定型数据，非阻塞 poll 写、3s 截止）；优先以 `EPOLLIN\|EPOLLEXCLUSIVE` 注册，`EINVAL` 则记 NOTE 回退普通注册；断言总字节与各写入者字节数精确 |

CTest：`test_combo`（标签 `ipc;combo;cross-process;modern`，TIMEOUT 90）。

### 15.3 S8-3 性能基准（tests/test_bench.c，CMake 选项 `IPC_LAB_ENABLE_BENCH`，默认 OFF）

- 往返延迟（输出 iterations、total_ms、ops/s、p50/p99 ns）：
  - pipe 1B RTT（N=20000）；AF_UNIX STREAM 1B RTT（N=20000）
  - SysV msg 同队列 type 往返（N=5000）；POSIX mq 同队列往返（N=5000）
  - memfd + 跨进程 futex RTT（fork 对端，N=2000，`FUTEX_WAIT/WAKE` 单字协议）
- 吞吐对照：io_uring NOP 批量提交+收割（batch=64、共 4096 ops，直接操作 SQ/CQ 环 + 单次 `io_uring_enter`）vs `getpid()` syscall 基线（N=4096）
- 注册名 `test_bench`（标签 `ipc;benchmark;cross-process`，TIMEOUT 120）；默认 ctest 不含，保持 §14.2 通过标准；结果数值追加至 RESULTS.md

### 15.4 S8-4 环境探针扩展（tests/test_probes.c 新增 `--case`，独立 CTest 条目，SKIP 77 模式）

| case | 探针 | 期望 |
|---|---|---|
| `process_vm` | 子进程上报已知缓冲地址，父进程 `process_vm_readv` 读取校验 | 通过则 PASS；`EPERM`/`EACCES`（ptrace 策略）→ SKIP 记录 errno |
| `fanotify` | `syscall(SYS_fanotify_init, FAN_CLASS_NOTIF, O_RDONLY\|O_CLOEXEC)` | 成功关闭即 PASS；`EPERM`/`ENOSYS` → SKIP |
| `hugetlb` | `MAP_HUGETLB` 匿名 mmap（2MiB）+ `SHM_HUGETLB` shmget 探针 | 任一失败记录 errno 后整用例 SKIP；成功则写入校验并清理 |
| `vmsplice_tee` | `vmsplice` 写 pipe + `tee` 复制（tee 不消费源）→ 双端读回校验 | `ENOSYS`/`EINVAL` → SKIP；成功 PASS |

CTest：`test_probes_process_vm`、`test_probes_fanotify`、`test_probes_hugetlb`、`test_probes_vmsplice_tee`（标签 `ipc;probe`，SKIP_RETURN_CODE 77）。

### 15.5 S8-5 质量工程（构建选项与脚本）

- CMake 缓存变量 `IPC_LAB_SANITIZE`（默认空；取值 `address` / `undefined` / `address,undefined`）：注入 `-fsanitize=... -fno-omit-frame-pointer -g` 编译与链接选项；独立目录 `ubuntu/build-sanitize/` 验证，ctest 须 0 FAIL
- flake 验证：`ctest --test-dir ubuntu/build --repeat-until-fail 20 -R 'test_(posix_mq|semaphores|epoll_events)'`，结果记录至 RESULTS.md
- `scripts/run-all.sh` 追加 `--bench` 与 `--sanitize` 便捷旗标

### 15.6 S8 验收与提交组织

- 验收：默认 ctest 0 FAIL 且新增用例全部纳入；`IPC_LAB_ENABLE_BENCH=ON` 下 `-L benchmark` 通过并产出数值；`IPC_LAB_SANITIZE=address` 轮 ctest 0 FAIL；repeat-until-fail 20 通过；残留扫描 clean；RESULTS.md 补 §七（S8 边界/组合/探针实测）与 §八（基准数值）、§九（质量工程）
- 提交序列（不 push）：1) `docs(plan)`: 本节落盘；2) `feat(ubuntu)`: S8-1/S8-2 边界与组合测试；3) `feat(ubuntu)`: S8-3/S8-4 基准与探针扩展；4) `build(ubuntu)`: S8-5 sanitizer 选项与脚本旗标；5) `docs(ubuntu)`: README/RESULTS 更新
- 边界约束不变：不修改系统配置；`setrlimit` 仅作用于测试自身进程；配额填充对象测试结束全部清理

---

## 附录 A：新会话执行此计划的提示词（可直接复制）

```text
你是本仓库的 C17/Linux IPC 实现工程师。现在开始执行已确认的实施计划，先完整读取计划文件：
/home/ssy/.codebuddy/plans/quantum-nebula-curie-ypRXiOhE.md

该计划是自包含的，包含环境实测基线、已确认决策、文档审核项 L1–L8、M01–M16 机制矩阵、目录与构建设计、测试/门控/验收矩阵、风险回退和执行步骤，无需任何历史会话上下文。请严格按计划 §14 的顺序执行：

1. 确认当前分支为 ubuntu、工作区干净，运行计划 §1.2 的环境复验命令；若环境漂移，先更新计划环境表与 RESULTS.md，不修改系统配置。
2. 将计划文件原文落盘为 ubuntu/PLAN.md（随首批提交进入仓库）。
3. 以独立文档 commit 按计划 §3.2 修改 docs/Linux-IPC机制调研.md 的 L1–L8（改前复核官方页面，改后校验 Mermaid/DOT 语法与图编号），此 commit 不混入代码。
4. 按 Phase 1 → Phase 6 顺序在 ubuntu/ 下实现：CMake 顶层只启用 C 与 C17（-std=c17、_GNU_SOURCE、-pthread、gcc 闸门）、构建目录 ubuntu/build/、纯 C 自建轻量测试框架、双进程 fork/execv("--child") 夹具、M01–M16 各自独立静态库与独立 CTest 测试 exe、统一 apps/ipc_demo.c、ubuntu/README.md 与 ubuntu/RESULTS.md。
5. 严格遵守：禁止 C++ 源文件/库/运行时，禁止任何第三方库（io_uring 用 <linux/io_uring.h> 裸 syscall，D-Bus 仅纯 C 最小线格式与 SASL 自测），不修改系统级配置（sysctl/seccomp/挂载/模块/装包），不触碰 win/、macos/ 与其他文档。
6. 环境不支持的机制（如 io_uring_setup 或 unshare(CLONE_NEWIPC) 返回 EPERM、/dev/binder 不存在）一律以 CTest 退出码 77 SKIP 并记录实际 errno；绝不伪造通过。所有阻塞等待必须有超时与子进程看门狗，测试结束清理 /tmp/ipc-lab-*、/dev/shm/ipc_lab_*、/dev/mqueue/ipc_lab_* 与 SysV IPC 对象。
7. 端到端验收按计划 §14.2 执行：cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug && cmake --build ubuntu/build -j && ctest --test-dir ubuntu/build --output-on-failure，并验证 Release 构建、check-pure-c.sh、残留扫描与 RESULTS.md 完整性；默认 ctest 须 0 FAIL。
8. 提交组织按计划 §14.1 的 S7，不执行 git push，除非我另行要求。

计划 §12 的决策已全部确认，无待决策阻断项；若执行中出现计划未覆盖的阻塞，先报告实际 errno 与备选方案，待我确认后再变更计划。
```

---

*本计划不包含任何实现代码。v1.4 已自包含落盘，三轮复审完成、全部决策已确认、无待决策阻断项；本会话不执行计划，新会话按附录 A 提示词 +【正式开发】指令执行。*

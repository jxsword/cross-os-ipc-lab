# Ubuntu (Linux) IPC 实测结果

记录日期：2026-12-25；执行基线：`ubuntu/PLAN.md` v1.4，分支 `ubuntu`。

## 一、环境快照（复验结果与计划 §1 一致）

| 项目 | 实测值 |
|---|---|
| 操作系统 | Ubuntu 26.04.1 LTS (Resolute Raccoon)，x86_64 |
| 内核 | `6.18.58.1-microsoft-standard-WSL2`（WSL2，`/proc/version` 为 Microsoft WSL2 内核） |
| 编译器 | `gcc (Ubuntu 16-20260322-1ubuntu1.1) 16.0.1 20260322 (experimental)`，`-std=c17`，`__STDC_VERSION__ == 201710L` |
| 构建工具 | CMake 4.4.3、GNU Make 4.4.1、glibc 2.43 |
| 关键 CONFIG（`/proc/config.gz`） | `CONFIG_SYSVIPC=y`、`CONFIG_POSIX_MQUEUE=y`、`CONFIG_POSIX_MQUEUE_SYSCTL=y`、`CONFIG_IPC_NS=y`、`CONFIG_IO_URING=y`、`CONFIG_MEMFD_CREATE=y`、`CONFIG_SHMEM=y`、`CONFIG_TMPFS=y`、`CONFIG_FUTEX=y`、`CONFIG_USER_NS=y`、`CONFIG_PID_NS=y` |
| 挂载 | `/dev/mqueue` mqueue (rw)、`/dev/shm` tmpfs (rw) |
| sysctl | `msg_default=10`、`msg_max=10`、`msgsize_default=8192`、`msgsize_max=8192`、`queues_max=256`、`msgmax=8192`、`msgmnb=16384`、`io_uring_disabled=0` |
| 资源/限制 | `RLIMIT_MSGQUEUE cur=max=819200`、`_SC_MQ_PRIO_MAX=32768`、`/proc/self/status Seccomp: 2`、`Seccomp_filters: 1` |
| 可选组件 | 无 `/dev/binder`（`ENOENT`）；无 `liburing.h`、`libdbus`、`cmocka` 等第三方库；`dbus-daemon` 未在依赖内 |

## 二、Phase 1 探针表（§5.1）实测值

| 探针 | 实测结果 | errno / 备注 |
|---|---|---|
| `__STDC_VERSION__ == 201710L`、头文件、裸 syscall 编译 | PASS | `test_common` / `test_toolchain_spike` |
| `memfd_create` + `F_ADD_SEALS` | PASS | — |
| `pidfd_open` | PASS | — |
| `io_uring_setup(8)` | PASS | `features=0x3ffff`、`sq_entries=8`、`cq_entries=16`、`IORING_FEAT_SINGLE_MMAP=1`、`IORING_FEAT_SQPOLL_NONFIXED=1` |
| `unshare(CLONE_NEWIPC)`（子进程） | SKIP 77 | `1 (EPERM, Operation not permitted)` |
| `mq_open` + `mq_unlink` | PASS | 名称须以 `/` 开头；缺前导 `/` 时实测 `EINVAL(22)` |
| `stat("/dev/mqueue")`、`stat("/dev/shm")`、rlimit、prio_max | PASS | 见环境快照 |
| `fork` + `execv("/proc/self/exe", "--child")` + `PR_SET_PDEATHSIG` | PASS | 见 `test_toolchain_spike` |
| `SO_PASSCRED` / `SCM_RIGHTS` / `SOCK_SEQPACKET` | PASS | 最小往返 6/6 断言通过 |

## 三、M01–M16 逐机制实测结果

CTest 合计 22 个用例：20 PASS、2 SKIP（退出码 77）、0 FAIL；`check_pure_c` PASS。断言明细来自 `ctest -V`。

| 模块 | CTest 用例 | 关键断言与实测行为 | errno / 结论 |
|---|---|---|---|
| M01 | `test_sync_primitives` | 跨进程 futex 等待/唤醒、process-shared mutex/cond 竞争（2000 次）、OFD 锁 `dup` 共享与独立 `open` 冲突、`flock` 与 `fcntl` 锁互不冲突 | 2021/2021 PASS；OFD/flock 冲突 `EAGAIN(11)`；PASS |
| M02 | `test_fd_passing` | `SCM_RIGHTS` 传 memfd、接收 fd 号不同且共享文件偏移、`SCM_CREDENTIALS` + `SO_PASSCRED`、`SO_PEERCRED`、`MSG_CTRUNC` 与多余 fd 自动关闭 | 17/17 PASS；PASS |
| M03 | `test_shared_memory` | SysV shm、POSIX shm_open、memfd+seals、MAP_PRIVATE COW 不回流、匿名 `MAP_SHARED\|MAP_ANONYMOUS` fork | `F_SEAL_*` 后写映射 `EACCES`、`ftruncate` `EPERM(1)`、重复 `F_ADD_SEALS` `EPERM(1)`；PASS |
| M04 | `test_pipes` | pipe2 7/1000/262144B 字节流、`PIPE_BUF` 双写者原子块、读端全关 `EPIPE`、写端全关 EOF、FIFO、`splice` | `splice` 探针 6B 成功；`EPIPE(32)`；PASS |
| M05 | `test_sysv_msg` | `mtype` 精确/负值升序选择、同类型 FIFO、满队列 `IPC_NOWAIT` 背压、显式 `IPC_RMID` | 空队列 `msgrcv` `ENOMSG(42)`、满队列 `msgsnd` `EAGAIN(11)`；PASS |
| M06 | `test_posix_mq` | 优先级 31/10/0、同优先级 FIFO、`mq_timedreceive` 超时、`mq_notify` 一次性通知与 `EBUSY`、mqd 入 epoll | `ETIMEDOUT(110)`、重复注册 `EBUSY(16)`；PASS |
| M07 | `test_semaphores` | SysV `SEM_UNDO` 恢复、`semtimedop` 唤醒、POSIX 命名 sem、`eventfd` 信号量/累加语义、`timerfd` 到期与撤防 | 30/30 PASS；PASS |
| M08 | `test_signals` | 标准信号不排队（10 次发送合并为 1–2 次）vs 实时信号 `sigqueue` 带值排队、`signalfd` 入 epoll、`SIGKILL/SIGSTOP` 不可阻塞 | 8/8 PASS；PASS |
| M09 | `test_unix_sockets` | STREAM/DGRAM/SEQPACKET 双进程、路径名与抽象名、`SO_PEERCRED` 校验子进程 pid | 42/42 PASS；PASS |
| M10 | `test_inet_sockets` | `127.0.0.1` 与 `::1` 回环 TCP 长度前缀帧回显、UDP 保界与超长数据报拒绝 | 31/31 PASS；UDP 超长 `EMSGSIZE/EINVAL`；PASS |
| M11 | `test_epoll_events` | epoll 同时汇合 pipe/eventfd/AF_UNIX/signalfd/timerfd/POSIX mqd 六类 fd、非阻塞读至 `EAGAIN`、ET 与 ONESHOT 对照 | 49/49 PASS；PASS |
| M12 | `test_pidfd` | `pidfd_open(PIDFD_NONBLOCK)`、`pidfd_send_signal(0)`、`poll(pidfd)` 退出可读、`pidfd_getfd` 成功且带 `FD_CLOEXEC`、与 `kill` 对照 | 13/13 PASS；退出后 `ESRCH(3)`；PASS（能力分档 5.1/5.3/5.6/5.10） |
| M13 | `test_io_uring` | `<linux/io_uring.h>` + 裸 syscall 建环、`IORING_OP_NOP`、双进程 fork 共享环 `WRITEV`/`READV` 经 pipe | 10/10 PASS；`features=0x3ffff`；PASS |
| M14 | `test_dbus_wire` / `test_dbus_wire_binder` | 纯 C SASL EXTERNAL + 16B 固定头/8B 对齐线格式方法调用/回复/信号双进程自测；Binder 能力探针 | D-Bus 14/14 PASS；Binder SKIP 77：`/dev/binder 不存在: ENOENT(2)` |
| M15 | `test_file_ipc` | `/tmp/ipc-lab-*` 原子发布 + `inotify IN_MOVED_TO`、`F_OFD_SETLK`/`flock` 冲突、`O_TMPFILE` 与 `renameat2(RENAME_NOREPLACE)` 探针 | 16/16 PASS；`O_TMPFILE` 可用；`flock` 冲突 `EWOULDBLOCK(11)`；PASS |
| M16 | `test_probes` / `test_probes_ipc_ns` / `test_probes_io_uring_policy` | 只读环境/策略探针；乙型 12.1/12.2 | 12.1 SKIP 77：`unshare(CLONE_NEWIPC) EPERM(1)`；12.2 PASS（`io_uring_setup` 成功） |

## 四、乙型事件 12.1 / 12.2 实际表现

- **12.1（IPC namespace 隔离）**：受当前 WSL2/seccomp 策略限制，`unshare(CLONE_NEWIPC)` 在独立子进程中返回 `EPERM(1)`；`test_probes_ipc_ns` 以退出码 77 SKIP，未修改任何系统策略，未伪造隔离成功。
- **乙型 12.2（io_uring 禁用）**：`/proc/sys/kernel/io_uring_disabled=0`，`io_uring_setup(8)` 实测成功（`features=0x3ffff`）；`test_probes_io_uring_policy` 与 M13 均 PASS，完成 NOP 与双进程共享环 `READV/WRITEV`。Docker 默认 seccomp 拦截属容器策略，本环境无 Docker；引用 [7] 已归一化到官方页面。

## 五、已接受文档修正 L1–L8（2026-12-25 官方页面复核）

| 编号 | 修改内容 | 复核来源 |
|---|---|---|
| L1 | `futef` → `futex/eventfd`（3 处） | 拼写修正 |
| L2 | `AF_UNIX SOCK_DGRAM` 改为「保留边界、无连接；Linux 上可靠且不重排，缓冲满时写阻塞或 `EAGAIN`；仅限本机」 | `man7 unix(7)` |
| L3 | `EFD_SEMAPHORE` 版本收敛为 `2.6.30`，状态 `S ✅` | `man7 eventfd(2)` |
| L4 | 引用 [6]/[7]/[11]/[12] 归一化至 man7 / `docs.docker.com`，[7] 引文改官方英文 | `man7 ipc_namespaces(7)`、`timerfd_create(2)`、`unix(7)`、Docker seccomp 文档 |
| L5 | `man-pages 6.19` → `man-pages 6.20`，记录访问日期 2026-12-25 | man7 COLOPHON（tarball `man-pages-6.20.tar.gz`） |
| L6 | G-L-L2-03/05/06 边标签与「0 次控制面拷贝 / 8 字节控制信息 / 1 次事务拷贝」一致 | 文中 5 要素标注 |
| L7 | G-L-L2-01 `优先级层 type=` → `类型层 type=` | 与 §3.2 SysV 按类型选择一致 |
| L8 | `RAM -backed` → `RAM-backed` | 排版修正 |

独立文档 commit：`docs(linux): 修正 Linux IPC 调研引用与表述 (L1-L8)`；改后校验 26 个图块引号与花括号平衡、25 个图编号与图预算表一致。

## 六、与调研文档的偏差/限制清单

1. 当前环境为 Ubuntu 26.04.1 + WSL2 `6.18.58.1` + gcc 16 + glibc 2.43，非文档 §10 的 Ubuntu 20.04 样本；关键 CONFIG 均开启，但 WSL2 策略限制 `unshare(CLONE_NEWIPC)`（`EPERM`）。
2. 无 `/dev/binder`（`ENOENT`），Binder 仅能力探针；无 `liburing`/`libdbus`/第三方 C 测试框架，io_uring 与 D-Bus 均为纯 C 最小实现。
3. POSIX MQ 上限较低（`msg_max=10`、`msgsize_max=8192`），SysV `msgmax=8192`/`msgmnb=16384`；测试参数均低于上限，未写 `/proc/sys/*`。
4. M15 定位为 L0「共享字节载体/文件锁辅助」对照实验，与文档 §1.1「普通文件不属于专门 IPC」边界一致，不冒充专门 IPC。
5. WSL2 下 `renameat2(RENAME_NOREPLACE)` 不产生 `IN_MOVED_TO` inotify 事件，故 M15 原子发布采用 POSIX `rename()`（同目录原子且触发 `IN_MOVED_TO`），`renameat2` 仅作能力探针记录。
6. 所有 SKIP 均记录实际 errno 或缺失条件：Binder `ENOENT(2)`、IPC namespace `EPERM(1)`；无伪造通过。测试结束无 `/tmp/ipc-lab-*`、`/dev/shm/ipc_lab_*`、`/dev/mqueue/ipc_lab_*` 与 `ipc_lab_*` SysV IPC 残留。

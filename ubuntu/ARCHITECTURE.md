# ubuntu/ 项目清单（ARCHITECTURE.md）

跨 OS IPC 实验工程 — Ubuntu (Linux) 分支。纯 C17 + gcc + CMake，M01–M16 机制矩阵与 S8 补充测试，基线见 `PLAN.md`，实测见 `RESULTS.md`。

```text
ubuntu/
├── apps/                          # 演示程序目录
│   └── ipc_demo.c                 # 统一角色化演示入口：--mechanism m01..m16 --role parent|child，逐一演示 M01–M16
├── cmake/                         # CMake 辅助脚本目录
│   ├── compiler_checks.cmake      # 工具链闸门：强制 gcc、C17、_GNU_SOURCE、-Wall/-Wextra/-Wpedantic，禁止 CXX
│   └── probes.cmake               # 配置期只读能力探针（/dev/mqueue、/dev/shm、/dev/binder、io_uring_disabled），仅输出不改变构建
├── include/                       # 公共头文件根目录
│   └── ipc_lab/                   # 唯一头文件命名空间，按模块一比一对应 src/ipc 实现
│       ├── common.h               # 通用工具：唯一对象命名、临时目录、单调时钟、精确读写、非阻塞设置
│       ├── dbus_wire.h            # M14：D-Bus 最小线格式编解码 + SASL EXTERNAL 握手 + /dev/binder 探针
│       ├── epoll_events.h         # M11：epoll 封装（create/add/mod/wait）
│       ├── error.h                # errno 格式化与 [角色] 前缀日志
│       ├── fd_passing.h           # M02：SCM_RIGHTS 传 fd（含 MSG_CTRUNC 变长 cmsg）、SCM_CREDENTIALS、SO_PEERCRED
│       ├── file_ipc.h             # M15：原子发布(rename)、inotify 封装、O_TMPFILE 探针
│       ├── harness.h              # 双进程夹具：fork+execv("--child")、PDEATHSIG、单调时钟有界等待、进程组看门狗
│       ├── inet_sockets.h         # M10：IPv4/IPv6 回环监听/连接 + 4 字节长度前缀帧
│       ├── io_uring_ipc.h         # M13：<linux/io_uring.h> 裸 UAPI 环（setup/mmap/提交/收割），零第三方依赖
│       ├── pidfd.h                # M12：pidfd_open/send_signal/getfd/wait_readable
│       ├── pipes.h                # M04：pipe2/FIFO 创建 + splice 探针
│       ├── posix_mq.h             # M06：POSIX 消息队列 send/timedreceive/notify/unlink 封装
│       ├── probes.h               # 能力探针入口：memfd/pidfd/io_uring/unshare(CLONE_NEWIPC)/mq/头文件自检/环境汇总
│       ├── semaphores.h           # M07：SysV sem(SEM_UNDO/semtimedop)、POSIX 命名 sem、eventfd、timerfd
│       ├── shared_memory.h        # M03：SysV shm、POSIX shm_open、memfd_create+seals
│       ├── signals.h              # M08：信号屏蔽、kill、sigqueue、signalfd
│       ├── sync_primitives.h      # M01：跨进程 futex、process-shared pthread 互斥/条件、OFD 锁、flock
│       ├── sysv_msg.h             # M05：System V 消息队列（类型选择/背压/IPC_RMID）
│       ├── test.h                 # 自建纯 C 测试框架：IPC_ASSERT/IPC_ASSERT_ERRNO/IPC_SKIP/SKIP 77 退出码语义
│       └── unix_sockets.h         # M09：AF_UNIX socketpair/path/abstract bind/listen/accept4/SO_PASSCRED
├── scripts/                       # 运维与合规脚本目录
│   ├── check-pure-c.sh            # 纯 C17 合规扫描（无 C++ 文件、仅系统库白名单、gcc 闸门），已注册为 CTest
│   └── run-all.sh                 # 一键验收：配置/构建/CTest/残留扫描；--release/--bench/--sanitize 旗标
├── src/                           # 源码根目录
│   ├── common/                    # 公共静态库 ipc_lab_common（所有模块与测试的底座）
│   │   ├── common.c               # common.h 实现：ipc_lab_* 命名、mkdtemp 临时目录、CLOCK_MONOTONIC、精确 IO
│   │   ├── error.c                # error.h 实现：strerror_r 线程安全格式化、ipc_log
│   │   ├── harness.c              # harness.h 实现：异步信号安全子路径、双端 setpgid、WNOHANG 轮询 + 超时 SIGKILL
│   │   ├── probes.c               # probes.h 实现：裸 syscall 探针（memfd/pidfd/io_uring/unshare）+ /proc 环境汇总
│   │   └── test.c                 # test.h 实现：断言计数、[PASS]/[FAIL]/[SKIP]/[SUM] 输出、累计失败统计
│   └── ipc/                       # M01–M15 机制实现（每模块独立静态库 libipc_lab_mXX.a）
│       ├── dbus_wire.c            # M14 实现：16B 固定头/8B 对齐线格式、SASL EXTERNAL 客户端与服务端
│       ├── epoll_events.c         # M11 实现：epoll_create1/ctl/wait（EINTR 安全）
│       ├── fd_passing.c           # M02 实现：SCM_RIGHTS 多 fd、变长控制缓冲（MSG_CTRUNC 语义）、凭据收发
│       ├── file_ipc.c             # M15 实现：mkstemp+rename 原子发布、inotify_init1/add_watch/读事件、O_TMPFILE
│       ├── inet_sockets.c         # M10 实现：INADDR_LOOPBACK/in6addr_loopback 0 端口监听、帧收发
│       ├── io_uring_ipc.c         # M13 实现：io_uring_setup + SINGLE_MMAP 环映射、SQE 推送、CQE 轮询收割
│       ├── pidfd.c                # M12 实现：pidfd 系列裸 syscall + poll 等退出
│       ├── pipes.c                # M04 实现：pipe2/mkfifo/splice 探针
│       ├── posix_mq.c             # M06 实现：mq_open/send/timedreceive/notify/unlink 薄封装
│       ├── semaphores.c           # M07 实现：semget/semtimedop、sem_open、eventfd、timerfd
│       ├── shared_memory.c        # M03 实现：shmget/shmat、shm_open+fruncate、memfd+fcntl(F_ADD_SEALS)
│       ├── signals.c              # M08 实现：pthread_sigmask、sigqueue、signalfd(-1, SFD_CLOEXEC)
│       ├── sync_primitives.c      # M01 实现：SYS_futex WAIT/WAKE、PROCESS_SHARED 互斥/条件、F_OFD_SETLK、flock
│       ├── sysv_msg.c             # M05 实现：msgget/msgsnd/msgrcv（4096B msgbuf 上限）/msgctl
│       └── unix_sockets.c         # M09 实现：SOCK_CLOEXEC socketpair、路径名/抽象名 bind、accept4
├── tests/                         # 独立 CTest 测试可执行源（一 exe 一用例，SKIP_RETURN_CODE 77）
│   ├── test_bench.c               # S8-3 基准（IPC_LAB_ENABLE_BENCH=ON 才注册）：pipe/AF_UNIX/SysV/MQ/futex RTT + io_uring NOP 吞吐
│   ├── test_combo.c               # S8-2 机制组合：SCM_RIGHTS+memfd+seals、pidfd_getfd+SCM_RIGHTS、epoll+uring、多写者汇聚
│   ├── test_common.c              # 测试框架与 common 自检（C17、唯一命名、errno 格式化、临时目录）
│   ├── test_dbus_wire.c           # M14：SASL+线格式双进程自测；--case binder 为 /dev/binder 能力探针（缺失 SKIP 77）
│   ├── test_edge_cases.c          # S8-1 边界：fd 耗尽(自身 rlimit)、MQ/SysV 配额(RUN_SERIAL)、名称边界、短读
│   ├── test_epoll_events.c        # M11：六类 fd 统一事件面 + ET/ONESHOT 语义对照
│   ├── test_fd_passing.c          # M02：SCM_RIGHTS 共享偏移、SCM_CREDENTIALS、SO_PEERCRED、MSG_CTRUNC 与 fd 泄漏检查
│   ├── test_file_ipc.c            # M15：inotify IN_MOVED_TO + 原子发布、OFD/flock 冲突、O_TMPFILE/renameat2 探针
│   ├── test_inet_sockets.c        # M10：127.0.0.1 与 ::1 TCP 帧回显、UDP 保界与超长数据报拒绝
│   ├── test_io_uring.c            # M13：NOP 探针 + fork 共享环双进程 READV/WRITEV 经 pipe
│   ├── test_pidfd.c               # M12：pidfd 生命周期、signal(0) 探针、getfd 回传、退出可读 poll
│   ├── test_pipes.c               # M04：7/1000/262144B 字节流、PIPE_BUF 双写者原子性、EPIPE、FIFO、splice
│   ├── test_posix_mq.c            # M06：优先级/同优先级 FIFO、timedreceive 超时、mq_notify 一次性与 EBUSY、epoll
│   ├── test_probes.c              # M16 + S8-4 探针入口：--case env|ipc_ns|io_uring_policy|process_vm|fanotify|hugetlb|vmsplice_tee
│   ├── test_semaphores.c          # M07：SEM_UNDO 恢复、semtimedop 唤醒、命名 sem、eventfd 信号量/累加、timerfd
│   ├── test_shared_memory.c       # M03：SysV/POSIX/memfd 跨进程共享、MAP_PRIVATE COW、seals 后写拒绝
│   ├── test_signals.c             # M08：标准信号不排队 vs 实时信号 sigqueue 排队、signalfd、SIGKILL/SIGSTOP 不可屏蔽
│   ├── test_sync_primitives.c     # M01：跨进程 futex、2000 次共享互斥竞争、OFD 锁 dup/独立 open 语义、flock
│   ├── test_sysv_msg.c            # M05：类型精确/负值升序选择、同类型 FIFO、msgmnb 背压 EAGAIN、空队列 ENOMSG
│   ├── test_toolchain_spike.c     # Phase 1 闸门：C17/头文件/裸 syscall 探针 + fork/execv 夹具最小往返
│   └── test_unix_sockets.c        # M09：STREAM/DGRAM/SEQPACKET 双进程、路径名/抽象名 + SO_PEERCRED
├── CMakeLists.txt                 # 顶层构建：仅 C、C17、gcc 闸门；ipc_lab_add_module/add_test 助手；S8 选项（IPC_LAB_ENABLE_BENCH/IPC_LAB_SANITIZE）
├── PLAN.md                        # 自包含实施计划基线（v1.5）：环境基线、决策、L1–L8、M01–M16 矩阵、§14 执行步骤、§15 S8
├── README.md                      # 使用说明：构建/演示/标签/夹具约定/S8 构建选项
└── RESULTS.md                     # 实测结果：环境快照、Phase 1 探针、M01–M16 断言明细、L1–L8 复核、S8 实测与基准数值
```

## 目录职责一览

| 目录 | 职责 | 构建产物 |
|---|---|---|
| `apps/` | 统一角色化演示 | `ipc_demo` 可执行 |
| `cmake/` | 工具链闸门与配置期探针 | （include） |
| `include/ipc_lab/` | 公共接口（一模块一头文件） | （include） |
| `scripts/` | 合规扫描与一键验收 | （脚本） |
| `src/common/` | 测试框架、双进程夹具、探针底座 | `libipc_lab_common.a` |
| `src/ipc/` | M01–M15 机制实现 | `libipc_lab_mXX.a` ×15 |
| `tests/` | 独立 CTest 用例（含 S8） | `test_*` 可执行 ×28（31 个 CTest 条目，`test_probes` 一个 exe 复用于 3 个条目） |

构建目录 `ubuntu/build/`、`build-release/`、`build-bench/`、`build-sanitize/` 均为生成物，已由根 `.gitignore` 覆盖，不入库。

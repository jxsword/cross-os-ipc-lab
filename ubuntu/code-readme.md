# code-readme.md — 代码阅读说明（从零到完整理解的渐进路径）

面向第一次接触本工程的读者，回答三个问题：**按什么顺序读、每个文件读什么、读到什么程度算懂**。

配套文档：`ARCHITECTURE.md`（有什么文件）、`README.md`（怎么构建运行）、`PLAN.md`（为什么这样设计）、`RESULTS.md`（实测到什么值）。本文管"怎么读懂"。

约定：全文使用**函数名锚点**（如 `ipc_uring_setup_ring()`）定位代码，不使用行号，避免代码演进后失效。每节末尾的"产出"是该节的自检标准，做不到就回读。

---

## §0 阅读前提与环境准备（约 10 分钟）

1. **跑通一轮**（没跑通过的代码读不踏实）：

   ```bash
   cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug
   cmake --build ubuntu/build -j
   ctest --test-dir ubuntu/build --output-on-failure
   ```

   预期：31 个 CTest 条目 0 FAIL，少数 SKIP（退出码 77，均为环境限制并记录 errno）。

2. **读一遍仓库硬约束**（决定所有代码形态）：`README.md` 仓库约束段 —— 纯 C17、禁止 C++、禁止第三方库（io_uring 用 `<linux/io_uring.h>` 裸 syscall、D-Bus 是手写线格式）、不修改系统配置。之后看到"为什么不用 liburing"之类的问题不再疑惑。

3. **对照全景**：打开 `ARCHITECTURE.md` 的 tree，建立"目录 → 产物"映射：`src/common/` → `libipc_lab_common.a`，`src/ipc/` → 15 个 `libipc_lab_mXX.a`，`tests/` → 28 个测试 exe。

4. **常备工具**：IDE 符号跳转；man 手册（§8 附录有按模块的清单）；调试三件套：
   - `ctest --test-dir ubuntu/build -V -R <名字>` 看单测完整输出（`[PASS]/[FAIL]/[SKIP]` 带文件:行号）
   - `strace -f -e trace=<syscall>` 跟踪某个测试的真实系统调用序列
   - `IPC_LAB_KEEP_TEMP=1` 保留 `/tmp/ipc-lab-*` 临时目录做事后检查

---

## §1 第 0 层：骨架与约定（先读 5 个文件）

目标：理解**构建图**与**测试协议**。这两个约定贯穿全部代码，先立规矩再看内容。

### 1.1 构建图 — `CMakeLists.txt`

按此顺序读：`ipc_lab_add_module()` → `ipc_lab_add_test()` / `ipc_lab_add_ipc_test()` → 各 `ipc_lab_add_ipc_test(... ipc_lab_mXX)` 调用 → 末尾三个选项块。

要点：
- 顶层 `project(... LANGUAGES C)` + `cmake/compiler_checks.cmake` 强制 gcc/C17/`_GNU_SOURCE`，看到 CXX 直接 FATAL_ERROR。
- 依赖方向恒定：`test_* → libipc_lab_mXX → libipc_lab_common`。common 是一切的地基，这解释了为什么先读 common。
- `SKIP_RETURN_CODE 77` 与 `TIMEOUT` 在这里统一注册——测试协议的"退出码语义"出处。
- S8 选项：`IPC_LAB_ENABLE_BENCH`（默认 OFF，基准不入默认验收）、`IPC_LAB_SANITIZE`（独立 sanitize 构建轮用）。

### 1.2 测试协议 — `include/ipc_lab/test.h` + `src/common/test.c`

读 `test.h` 全部宏，再读 `test.c` 的五个函数：`ipc_test_begin()` / `ipc_test_assert()` / `ipc_test_assert_errno()` / `ipc_test_skip()` / `ipc_test_end()`。

必须吃透的三条协议：
1. **退出码语义**（`ipc_test_end()`）：有 FAIL → 1；纯 SKIP（passed==0 且 skipped>0）→ 77；其余 → 0。混合 pass+skip 返回 0 但汇总 skip 原因——这是"诚实记录环境限制"的机制基础。
2. **累计失败**（`ipc_test_cumulative_failed`）：一个 exe 跑多个子测试（如 `test_unix_sockets.c` 五个子测试）时，`ipc_test_begin()` 会重置单轮计数，累计计数防止子测试失败被后续 PASS 掩盖。
3. **`IPC_SKIP` 是 `goto cleanup`**：每个测试函数都有 `cleanup:` 单出口做资源清理，这是全仓库的固定模式（§7 专题精读）。

### 1.3 通用工具 — `common.h/.c` 与 `error.h/.c`

逐个扫一遍签名即可，重点是它们在后续每个测试里都会出现：
- `ipc_lab_unique_name()`：对象命名 `ipc_lab_<module>_<pid>_<seq>`（<96 字节），跨进程不冲突、可辨认、可清理。
- `ipc_lab_temp_dir()` / `ipc_lab_cleanup_temp_dir()`：`/tmp/ipc-lab-XXXXXX` 生命周期；`IPC_LAB_KEEP_TEMP=1` 调试开关。
- `ipc_lab_now_ms()` / `ipc_lab_sleep_ms()` / `ipc_lab_wait_readable()`：所有"有界等待"的地基（`CLOCK_MONOTONIC`，绝不用 `alarm`/`SIGALRM`）。
- `ipc_lab_read_exact()` / `ipc_lab_write_exact()`：EINTR 循环；STREAM 半包重组全靠它（§4 会回来看）。
- `ipc_format_errno()` / `ipc_log()`：注意 `error.c` 里双缓冲轮换的实现原因（同一 `fprintf` 里格式化两个 errno 不能共用一个 static 缓冲）。

**产出**：能回答"一个测试怎么变成 CTest 条目""77 从哪来""为什么禁止 SIGALRM"。

---

## §2 第 1 层：双进程夹具（理解所有测试的运行模型）

目标：吃透 `ipc_harness_spawn()` 之后，**全仓库所有 `--child` 分派代码都不再需要逐行读**——它们是同一个模式的重复。

### 2.1 `include/ipc_lab/harness.h` + `src/common/harness.c`

按执行顺序读 `ipc_harness_spawn()`：

1. 栈上构造 `argv = {"/proc/self/exe", "--child", <role>, <extra...>, NULL}`——exec 自己，所以**每个测试 exe 既是测试又是子进程载体**。
2. `fork()` 后子进程只做异步信号安全的事：`prctl(PR_SET_PDEATHSIG, SIGKILL)` → `getppid() != parent` 则 `_exit(128)`（消除父先亡竞态）→ `setpgid(0,0)` → 对 `inherit_fd` 清 `FD_CLOEXEC`（**唯一**允许过 exec 的 fd）→ `execv`。
3. 父进程也 `setpgid(pid, pid)`：双端调用规避 exec 竞态（忽略 `EACCES`）。
4. `ipc_harness_wait()`：`waitpid(WNOHANG)` + 2ms `nanosleep` 轮询 + `CLOCK_MONOTONIC` 截止时间；超时先 `kill(-pid, SIGKILL)` 再 `kill(pid, SIGKILL)`（进程组 + 兜底）。

### 2.2 范本 — `tests/test_toolchain_spike.c`

这是第一个完整测试，也是后续所有测试的模板。读三个东西：
- `main()` 开头的 `--child` 分派（`child_fd_pass()` / `child_harness()`）——之后所有测试的 main 都长这样。
- `probe_harness_and_fd()`：完整的"spawn → 传 fd → 等待 → 断言退出码"闭环。
- `IPC_SKIP` 的 `goto cleanup` 用法与 `sv[2] = {-1,-1}` 防重复关闭的初始化约定。

**产出**：徒手画出 `test_toolchain_spike` 的父子时序图（fork 点、exec 点、fd 继承点、等待点、清理点）。画得出，进入下一层；画不出，回读 `ipc_harness_spawn()`。

---

## §3 第 2 层：能力探针（环境感知层）

目标：理解"**机制可用性是探测出来的，不是假设出来的**"。

### 3.1 `include/ipc_lab/probes.h` + `src/common/probes.c`

七个探针过一遍：`ipc_probe_headers()`（C17 编译期断言）、`ipc_probe_memfd()`、`ipc_probe_pidfd()`、`ipc_probe_io_uring()`、`ipc_probe_unshare_ipc_ns()`（fork 子进程探测，errno 经退出码传回）、`ipc_probe_posix_mq()`、`ipc_probe_env_summary()`（读 `/proc`，只输出不改系统）。

约定：探针失败 **不抛错**，返回 -1 + 设置 errno，由调用方决定记 NOTE 还是 SKIP——这是"环境差异是事实不是失败"的落地。

### 3.2 `tests/test_probes.c` — 七个 `--case` 入口

`test_env()`（只读汇总）、`test_ipc_ns()`（WSL2 `EPERM` → SKIP 77）、`test_io_uring_policy()`（本机可用 → PASS）、`test_process_vm()`（控制管道保活 + `process_vm_readv`）、`test_fanotify()`（`EPERM`）、`test_hugetlb()`（`ENOMEM`）、`test_vmsplice_tee()`（PASS）。对照 `RESULTS.md` §七的实测值读。

**产出**：能复述 SKIP 77 决策树——"探针失败且属环境限制 → `IPC_SKIP`（记录 errno）→ 纯 skip 则退出 77 → CTest 标记 Skipped；绝不伪造通过"。

---

## §4 第 3 层：经典机制 M01–M10（主线，工作量最大）

**每个模块用同一个四步模板**，不要变：

> ① 读头文件全部签名（5 分钟，建立 API 面）→ ② 读实现要点（函数名锚点，只追关键路径）→ ③ 读对应测试的断言清单（这就是"懂了"的验收标准）→ ④ 做一个动手实验（改代码观察行为变化，然后还原）。

推荐顺序与理由：**从单向到双向、从无名到命名、从数据面到同步面，最难的 futex 和 fd 传递放最后**（它们依赖前面所有概念）。

### 4.1 M04 pipes（起步：最简单的单向字节流）

- ① `pipes.h`：`ipc_pipe_open()`、`ipc_fifo_create()`、`ipc_pipe_splice_probe()`。
- ② 实现 60 行，全部读完。
- ③ `test_pipes.c`：`child_stream_reader()`（读到 EOF、字节序校验）、`child_atomic_writer()` + 主流程的原子块统计（`PIPE_BUF` 内写不交错）、EPIPE 段（`pthread_sigmask` 屏蔽 SIGPIPE 后 `write` 得 `EPIPE`——注意 pipe 没有 `MSG_NOSIGNAL`）、`child_fifo_reader()`。
- ④ 实验：把原子测试的块大小从 `PIPE_BUF/2` 改成 `PIPE_BUF*2`，观察交错计数（`bad_fill`/`cur_fill==-2` 逻辑被触发）后还原。

### 4.2 M09 unix sockets（全双工 + 保界 + 凭据）

- ① `unix_sockets.h`。
- ② 要点：`ipc_unix_socketpair()` 恒加 `SOCK_CLOEXEC`；`ipc_unix_bind_abstract()` 手工构造 `sun_path[0]='\0'` + `addrlen = offsetof+1+len`——抽象名的长度语义全在 addrlen 里。
- ③ `test_unix_sockets.c`：`test_pair_type()` 三种 type（注意 STREAM 分支用 `ipc_lab_read_exact` 按帧长重组——STREAM 无边界）、`test_named()` 的 `SO_PEERCRED` pid 校验（`peer.pid == pid`）。
- ④ 实验：把 `SOCK_SEQPACKET` 换成 `SOCK_DGRAM` 再换回，观察 `child_pair()` 里边界语义差异。

### 4.3 M10 inet sockets（跨协议栈 + 帧协议）

- ① `inet_sockets.h`：注意 `ipc_inet_send_frame()`/`ipc_inet_recv_frame()` 的 4 字节大端长度前缀——应用层成帧是 TCP 必修课。
- ② 要点：`ipc_inet_listen()` 绑 `127.0.0.1`/`::1` + 端口 0 + `getsockname` 回读；失败时 `errno` 保存-恢复-关闭的固定写法。
- ③ `test_inet_sockets.c`：`child_tcp()`/`test_tcp()` 的三帧回显；`child_udp()` 的超长数据报（70000B → `EMSGSIZE`）；UDP 回传用 `recvfrom` 拿对端地址（目标端口语义）。
- ④ 实验：把 UDP 超长改成 65507/65508 找边界。

### 4.4 M05 SysV msg（类型选择语义）

- ① `sysv_msg.h`：`struct ipc_sysv_msgbuf` 的 `long mtype` 前缀——SysV 消息的"类型"是消息的一部分。
- ② 要点：`ipc_sysv_msg_recv()` 的 `mtype` 参数如何透传 `msgrcv`（正数精确、负数为"≤|mtype| 的最小类型"、0 任意）。
- ③ `test_sysv_msg.c`：`child_sender()` 发 4 种类型 + 背压（4×4000B 逼近 `msgmnb=16384` 后 `IPC_NOWAIT` 得 `EAGAIN`）；父进程按 1→1→-100→3 的顺序收，验证选择语义；空队列 `ENOMSG`（不是 EAGAIN）。
- ④ 实验：把 `-100` 改成 `-1`，观察第三个 `msgrcv` 变 `ENOMSG`（type=2 被排除）。

### 4.5 M06 POSIX mq（优先级 + 通知）

- ① `posix_mq.h`。
- ② 要点：`ipc_posix_mq_open()` 对 `mqd_t` 与 `int` 的转换；名称必须以 `/` 开头（先导 `/` 缺失 → `EINVAL`，`test_toolchain_spike` 实测过）。
- ③ `test_posix_mq.c`：优先级 31>10>0 出队序、同优先级 FIFO；阻塞描述符才能测 `mq_timedreceive` 的 `ETIMEDOUT`（非阻塞得 `EAGAIN`）；`mq_notify` 一次性语义（`EBUSY` 双注册 + 收到消息后 disarm + `mq_notify(ro, NULL)` 显式解除）；mqd 入 epoll。
- ④ 实验：把 `mq_maxmsg=4` 的 attr 去掉（用 NULL 默认），观察 `mq_receive` 缓冲长度要求变化。

### 4.6 M07 semaphores / eventfd / timerfd（四合一通知面）

- ① `semaphores.h`：五组 API（SysV sem、POSIX 命名 sem、eventfd、timerfd）。
- ② 要点：`ipc_eventfd_read/write` 就是 8 字节 read/write；`ipc_timerfd_set_relative_ns()` 的 `it_interval=0` 单次语义。
- ③ `test_semaphores.c`：`child_sem_undo()` + 父进程 `SETVAL=1` → 子进程 `-1+SEM_UNDO` 退出后 `GETVAL` 回到 1（内核自动回滚）；`semtimedop` 有界等待；eventfd `EFD_SEMAPHORE` 读 1 递减 vs 累加语义；timerfd 到期读数与撤防后 poll 超时。
- ④ 实验：去掉 `EFD_SEMAPHORE` 标志，观察 `ipc_eventfd_read()` 返回从 1 变成累计值 3。

### 4.7 M08 signals / signalfd（把异步变成可 poll 的同步）

- ① `signals.h`。
- ② 要点：`ipc_signalfd_create()` 内部恒加 `SFD_CLOEXEC`；**先 `ipc_sig_block()` 再建 signalfd** 的顺序是正确性要求（否则信号走默认处置）。
- ③ `test_signals.c`：`child_sender()` 发两次 `SIGUSR1` + 两次带值 `SIGRTMIN`；父进程断言标准信号 1≤n≤2（不排队会合并）而实时信号 11/22 各恰一次（排队）；`SIGKILL/SIGSTOP` 加入 mask 后 `sigismember` 仍为 0（内核静默忽略）。
- ④ 实验：不 block 直接 kill 自己，观察进程被默认处置终止。

### 4.8 M01 sync primitives（跨进程同步三件套，最深的经典模块）

- ① `sync_primitives.h`：`ipc_sync_area`（futex 字 + 进程共享 mutex/cond + 计数器，整体放进共享内存）。
- ② 要点：`ipc_sync_futex_wait/wake` 对 `_Atomic int*` 与内核 `int*` 的衔接；`ipc_sync_area_init()` 用 `PTHREAD_PROCESS_SHARED` 属性——**普通 mutex 放共享内存不能跨进程用**；`ipc_sync_ofd_setlk()` 的 `F_OFD_SETLK`。
- ③ `test_sync_primitives.c`：futex 靠 `wake` 才醒（父 sleep 40ms 再置 1 + wake）；双进程各 1000 次 mutex 自增收敛到 2000；**OFD 锁语义**——`dup` 出的 fd 同属一个 open file description 不冲突（子进程 `child_ofd()` 拿 dup fd 加锁成功），独立 `open()` 的 fd 冲突（`EAGAIN`）；flock 与 fcntl 锁互不干扰。
- ④ 实验：把 `pthread_mutexattr_setpshared` 改 `PTHREAD_PROCESS_PRIVATE`，观察跨进程加锁失败后还原。

### 4.9 M02 fd passing（能力传递，后续 M03/M12 的前置）

- ① `fd_passing.h`：注意 `ipc_fd_recv()` 与 `ipc_fd_recv_with_cmsg_cap()` 的关系（前者给后者传默认控制缓冲大小）。
- ② 要点：`ipc_fd_send_multi()` 中"STREAM 传 ancillary 必须至少 1 字节正文"；接收侧控制缓冲要预留 `CMSG_SPACE(struct ucred)`——接收方开了 `SO_PASSCRED` 时内核会自动附带凭据 cmsg，缓冲不够会连 SCM_RIGHTS 一起 `MSG_CTRUNC`（这是踩过坑修出来的，见 `test_fd_passing.c` step1 的教训）。
- ③ `test_fd_passing.c`：`child_partner()` 三步协议——SCM_RIGHTS 收 fd 且 fd 号不同、**共享文件偏移**（发送端 lseek(3)，子读 2B 到 "34"，父再读得 "56"）；`SCM_CREDENTIALS`/`SO_PEERCRED`；step3 用 `ipc_fd_recv_with_cmsg_cap()` 主动制造 `MSG_CTRUNC`，多余 fd 被内核自动关闭（`count_open_fds()` 前后相等防泄漏）。
- ④ 实验：把 step3 的 cmsg_cap 加大（`CMSG_SPACE(ucred)+CMSG_SPACE(int*2)`），观察 MSG_CTRUNC 消失。

### 4.10 M03 shared memory（匿名 → 命名 → seal）

- ① `shared_memory.h`。
- ② 要点：`ipc_shm_memfd_create()` 用 `MFD_ALLOW_SEALING`；`ipc_shm_memfd_seal()` 就是 `fcntl(F_ADD_SEALS)`；**seal 前必须解除所有可写映射**（含自己的），否则 `F_SEAL_WRITE` 报 `EBUSY`。
- ③ `test_shared_memory.c`：SysV（`IPC_PRIVATE` + shmid 经 argv 传递）、POSIX（名字传递）、memfd（**fd 经 SCM_RIGHTS 传递**——匿名对象共享的正确姿势）；`child_cow()` 验证 `MAP_PRIVATE` 写不回流；seal 后 `PROT_WRITE` mmap `EACCES/EPERM`、`ftruncate` `EPERM`、重复 `F_ADD_SEALS` `EPERM`；`test_anon_shared()` 用无 exec 的 fork 测 `MAP_SHARED|MAP_ANONYMOUS`（exec 会摧毁映射，所以匿名共享只能同镜像 fork）。
- ④ 实验：把 seal 顺序改成"先 seal 再 munmap"，观察 `EBUSY`。

**§4 产出**：对每个模块能不看代码说出"API 面 + 一个核心语义 + 一个实测 errno"。

---

## §5 第 4 层：现代机制 M11–M15

### 5.1 M11 epoll（统一事件面）

`epoll_events.h/.c` 是薄封装，重心在 `tests/test_epoll_events.c` 的 `main()`：六个数据结构（pipe/eventfd/AF_UNIX/signalfd/timerfd/mqd）如何注册进同一个 epoll 实例、`seen` 位掩码聚合、每个就绪 fd 的"读尽到 EAGAIN"模式；`ep2` 上的 **ET**（部分读后不再通知）与 **EPOLLONESHOT**（必须 `EPOLL_CTL_MOD` 重挂）对照。
实验：ET 分支把"读 1 字节"改成"读尽"，观察 50ms epoll_wait 是否提前返回。

### 5.2 M12 pidfd（进程句柄化）

`pidfd.h/.c` 是四个裸 syscall 封装。读 `tests/test_pidfd.c` 的 `child_target()` 与父流程：`pidfd_open(PIDFD_NONBLOCK)` → `send_signal(pidfd, 0)` 探活 → `pidfd_getfd()` 取回的 fd 自带 `FD_CLOEXEC`（`fcntl F_GETFD` 断言）→ `poll(pidfd)` 在子进程退出时变可读（**pidfd 就是可 poll 的进程对象**）→ 退出后 `send_signal(0)` 得 `ESRCH` 且与 `kill(pid,0)` 一致（无 PID 重用竞态）。
实验：把 `PIDFD_NONBLOCK` 去掉，对比行为。

### 5.3 M13 io_uring（裸 UAPI，全仓库最需要对照手册的模块）

读法：先开 `io_uring_setup(2)`/`io_uring_enter(2)` 手册，再读 `io_uring_ipc.h` 的 `ipc_uring_ring` 结构（`sq_ring/cq_ring/sqes` 三块 mmap、head/tail/flags 指针、`sq_array`），然后按生命周期读 `io_uring_ipc.c`：
`ipc_uring_setup_ring()`（`IORING_FEAT_SINGLE_MMAP` 分支决定 cq_ring 是否复用 sq_ring 映射）→ `ipc_uring_submit_*()`（`ipc_uring_push_sqe()`：写 SQE → 写 sq_array → release 存 tail → 一次 enter）→ `ipc_uring_wait_cqe()`（poll 环 fd + `IORING_ENTER_GETEVENTS` → acquire 读 tail → 取 CQE）→ `ipc_uring_advance_cq()`（release 存 head）。
测试 `tests/test_io_uring.c`：`child_ring_writer()` 与父进程**各自只消费自己 user_data 的 CQE**——共享环的并发收割协议。注意 `READV/WRITEV` 的 `len` 是 iovec 个数不是字节数（易错点）。
实验：`entries` 改 0，观察 `EINVAL`。

### 5.4 M14 D-Bus wire（手写协议 = 学线格式最好的教材）

读 `dbus_wire.c` 按三层：`ipc_dbus_sasl_client()`/`ipc_dbus_sasl_server()`（`AUTH EXTERNAL <hex-uid>` / `OK <guid>` / `BEGIN`，逐行 poll 读）；`ipc_put_string_field()`/`ipc_put_u32_field()`（字段 = 8B 对齐 + code + 变体签名 + 4B 对齐值）；`ipc_dbus_message_encode()`/`ipc_dbus_message_decode()`（16B 固定头 `'l',type,flags,ver,body_len,serial,fields_len`，body 起点对齐 8）。
测试 `tests/test_dbus_wire.c`：`child_client()` 与 `test_wire()` 的三消息往返（CALL→RETURN→SIGNAL），断言 `n % 8 == 0`；`test_binder()` 探 `/dev/binder`。
实验：在 `ipc_dbus_message_encode()` 里去掉一个 `ipc_align8`，观察解码器报 `EBADMSG`。

### 5.5 M15 file/inotify（L0 对照实验）

读 `file_ipc.c`：`ipc_file_publish()`（mkstemp + `rename()` 同目录原子替换——注释解释了为何不用 `renameat2(RENAME_NOREPLACE)`：WSL2 下它不产生 `IN_MOVED_TO`）、`ipc_inotify_next_event()`（**一次 read 可能返回多个事件**，调用方必须按 `inotify_event.len` 遍历——这是修过的 bug）。
测试 `tests/test_file_ipc.c`：子进程发布 → 父进程 inotify 捕获 `IN_MOVED_TO` → 读回内容；OFD/flock 冲突；`O_TMPFILE`/`renameat2` 能力探针。

**§5 产出**：能解释"为什么 io_uring 需要 acquire/release 语义"和"D-Bus 头为什么 16 字节"。

---

## §6 第 5 层：组合与边界（S8，检验跨模块理解）

- `tests/test_combo.c` 四场景按序读：`test_combo_shm()`（SCM_RIGHTS 传 memfd → 双端映射 → 解映射后 seal）→ `test_combo_getfd()`（pidfd_getfd 取 fd → 再经 SCM_RIGHTS 回传——**fd 的两种跨进程获得路径闭环**）→ `test_combo_epoll_uring()`（fork 共享环 + epoll 唤醒 + uring READV）→ `test_combo_multiproducer()`（`EPOLLEXCLUSIVE` 回退注册 + 字节精确聚合）。
- `tests/test_edge_cases.c` 学习**错误路径读法**：`case_nofile()`（自身 `setrlimit` + 内核不强制时返回 77 的诚实降级）、`case_mq_quota()`/`case_sysv_quota()`（配额填充 + 有界 cap + 全量清理）、`test_name_boundaries()`（直接构造内核路径触发 `EINVAL`/`ENAMETOOLONG`）、`test_partial_reads()`（STREAM 半包）。
- `tests/test_bench.c` 学习**测量方法**：`now_ns()` 单调采样、`report()` 排序取 p50/p99、`futex_ponger()` 递增序号握手（为什么单字协议会丢唤醒）。

**产出**：能独立设计一个"跨两个模块"的新组合测试。

---

## §7 第 6 层：横切专题（精读收尾，回答"为什么处处这样写"）

1. **清理协议**：为什么 cleanup 单出口 + `goto`；SysV 对象为什么能在父进程 `IPC_RMID`（`test_sysv_msg.c`）、`SEM_UNDO` 为什么能跨进程回滚（`test_semaphores.c`）、POSIX 命名对象谁 unlink（先 `cleanup_leftover_mqueues()` 防历史残留）。
2. **有界等待纪律**：数一数全仓库有多少 `deadline` 变量；找出唯一允许无限阻塞的位置（`accept`/`recv` 等，它们都配了 `SO_RCVTIMEO` 或依赖对端协议保证）。
3. **errno 记录规范**：`IPC_ASSERT_ERRNO` 的"先求值再取 errno"宏展开为什么这么写；`RESULTS.md` 每条 SKIP 都有 errno 是怎么保证的。
4. **共享内存并发原语**：`io_uring_ipc.c` 的 `memory_order_acquire/release` 分别保护什么（SQ/CQ 索引的跨进程可见性）。
5. **基准方法**：为什么 warmup、为什么排序取分位、`getpid()` 基线的作用（校准 syscall 开销量级）。

---

## §8 附录

### 8.1 阅读自查 20 题（能答 16 题以上算完整理解）

1. 测试 exe 为什么能 exec 自己？`--child` 分派放在 main 哪个位置？
2. `PR_SET_PDEATHSIG` 之后为什么还要 `getppid()` 检查？
3. 为什么父子双端都调 `setpgid`？只调一端会怎样？
4. CTest 的 77 是谁返回的？混合 pass+skip 时返回什么？
5. `ipc_test_cumulative_failed` 解决什么问题？
6. `inherit_fd` 之外，还有什么 fd 能过 exec？谁负责清 `FD_CLOEXEC`？
7. `SO_PASSCRED` 开在哪个端？自动附带凭据对接收缓冲有什么要求？
8. `MSG_CTRUNC` 后多余的 fd 去哪了？怎么证明没有泄漏？
9. SysV `msgrcv` 的 mtype=-100 与 -1 语义差别？
10. POSIX MQ 名字为什么必须以 `/` 开头？缺了会是什么 errno？
11. `EFD_SEMAPHORE` 与普通 eventfd 的 read 语义差别？
12. OFD 锁在 dup 出的 fd 间冲突吗？独立 open 呢？flock 与 fcntl 锁互相影响吗？
13. memfd seal 前为什么要解除自己的可写映射？
14. 匿名 `MAP_SHARED|MAP_ANONYMOUS` 为什么只能用无 exec 的 fork 测？
15. STREAM 半包用什么重组？测试里哪两处显式制造了短读？
16. ET 模式下部分读后还会通知吗？ONESHOT 怎么重挂？
17. `pidfd_getfd` 与 `SCM_RIGHTS` 各自的权限模型差异？
18. io_uring 的 SQE `len` 对 READV 是什么单位？SQ/CQ 索引用什么内存序？
19. D-Bus 头为什么是 16 字节？body 对齐要求是什么？
20. `renameat2(RENAME_NOREPLACE)` 在本环境与 inotify 的实测矛盾是什么？工程怎么绕开？

### 8.2 man 手册清单（按阅读层）

- §1–§3：`signal(7)`、`prctl(2)`、`setrlimit(2)`、`waitpid(2)`、`fork(2)`、`execve(2)`
- §4：`pipe(2)/pipe(7)`、`fifo(7)`、`unix(7)`、`ip(7)`、`svipc(7)`、`mq_overview(7)/mq_notify(2)`、`sem_overview(7)`、`eventfd(2)`、`timerfd_create(2)`、`signal(7)`、`signalfd(2)`、`sigqueue(3)`、`futex(2)`、`fcntl(2)`（F_OFD_SETLK）、`flock(2)`、`recvmsg(2)/cmsg(3)`、`shm_overview(7)`、`memfd_create(2)`
- §5：`epoll(7)`、`pidfd_open(2)/pidfd_send_signal(2)/pidfd_getfd(2)`、`io_uring_setup(2)/io_uring_enter(2)/io_uring(7)`、`inotify(7)`、`rename(2)/renameat2(2)`、D-Bus Specification（§Message Marshaling / §Authentication）
- §6：`process_vm_readv(2)`、`fanotify(7)`、`vmsplice(2)/tee(2)/splice(2)`、`getrlimit(2)`

### 8.3 动手实验索引（改完记得还原）

| 机制 | 实验 | 预期观察 |
|---|---|---|
| M04 | 原子块 > PIPE_BUF | 块内交错被检出 |
| M05 | mtype -100 → -1 | type=2 收不到，`ENOMSG` |
| M06 | attr 改 NULL | `mq_receive` 缓冲长度约束变化 |
| M07 | 去掉 `EFD_SEMAPHORE` | read 返回累加值 |
| M08 | 不 block 先 kill | 进程被默认处置终止 |
| M01 | mutex 改 PROCESS_PRIVATE | 跨进程加锁失败 |
| M02 | 放大 cmsg_cap | `MSG_CTRUNC` 消失 |
| M03 | 先 seal 后 munmap | `F_SEAL_WRITE` 得 `EBUSY` |
| M10 | UDP 65507/65508 | EMSGSIZE 边界 |
| M11 | ET 读尽 | 后续 50ms wait 不返回 |
| M13 | entries=0 | `io_uring_setup` 得 `EINVAL` |
| M14 | 去 align8 | 解码 `EBADMSG` |
| S8-1 | soft limit 改 8 | 强制内核 EMFILE；WSL2 仍 77 |

### 8.4 推荐阅读总时长

§0–§3 约 1.5 小时；§4 约 4–5 小时（每模块 25–30 分钟）；§5 约 3 小时（io_uring/D-Bus 各 1 小时）；§6–§8 约 2 小时。合计 1–2 个工作日可完整吃透。

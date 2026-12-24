---
文档性质：正式调研报告分档（按《三大系统IPC机制调研计划.md》第 14 章拆分）
时间基准：2026-12-22（Asia/Shanghai）
数据截至：2026-12-22
对应骨架章节：3.x / 8.3 / 8.5 Linux 部分 / 9 乙型第 6 条 / 10.x 全章 / 11 图预算 Linux 档
口径摘要版本：v1.0（正式调研核验后修订）
术语表指针：`IPC术语中英文对照表.md`（138 条，唯一术语锚点）
规范定义位置：`三大系统IPC原理对比专题报告.md`（L0~L3、12+6 维、打分口径、范式决策、图形语法、证据分级、官方 URL 全表）
---

# Linux 进程间通信（IPC）机制调研

> 遵循原则：仅涉及详细原理，不编写代码；图形语法代码块为图表源码，不属程序代码。
> 取证编号：正文中的 `[n]` 为取证编号，对应《三大系统IPC原理对比专题报告.md》「官方参考资源 URL 全表」的锚点条目；各档不复制 URL 列表。
> 图编号：`G-<档前缀>-<层号>-<序号>`；机制条目编号 `M-<档前缀>-<序号>`；乙型事件编号 `D-<档前缀>-<序号>`；交叉引用统一写 `见 <文件名> §<章节>`。

## 本档适用口径摘要（≤1 页，方案 B）

| 项 | 摘要 |
|---|---|
| 四层模型 | L0 场景层（纯结构化，不出现内核术语）→ L1 接口层（结构化为主 + 可选 OOP 契约段）→ L2 系统抽象层（结构化+OOP 混合）→ L3 内核实现层（纯结构化）；核心机制走完 L3，遗留/边缘只到 L2 |
| 维度清单 | 12 主维 + 6 扩展维；扩展维 ①官方推荐度/弃用状态/支持起点 ②身份校验强度与攻击面 ③故障模式与生命周期托管 为选择策略矩阵强制项 |
| 打分口径 | 1–5 分，每维写明 1 分端与 5 分端；分组权重与打分依据一并给出；附主观性声明，第三方实测性能数据不进结论 |
| 语法决策原则 | Mermaid 默认；仅当语义完备性/标注承载力/规模布局/独立渲染出现缺口时，用 PlantUML、Graphviz 画互补图，不替换不同义重复；每机制族至少 1 张 Mermaid 主图 |
| 范式标注 | `结构化` / `结构化+OOP`；L0 与 L3 一律结构化；OOP 术语仅用于官方明示对象模型/IDL 的框架层 |
| 证据分级缩写 | S 官方规范/文档；A 官方实现与发布物；B 官方社区；C 学术旁证；未验证第三方结论禁止进结论 |
| 支持状态 | ●原生支持 / ◐受限或需额外授权 / ◌已弃用或不再推荐 / ○已移除或不可用；并区分「官方文档明示」「官方发布物推定」「待验证/未确认」 |
| 术语与规范 | 术语锚点见 `IPC术语中英文对照表.md`；完整口径定义、官方 URL 全表、图预算规范见《三大系统IPC原理对比专题报告.md》 |

---

> 时间基准：2026-12-22（Asia/Shanghai）。本文是后续加工用正式调研正文，只做原理与证据整理，不提供程序代码。
> 证据等级：S=官方规范/官方文档；A=官方实现、源码、发布物；B=官方社区；C=学术旁证。正文结论仅以 S/A 为主，弱来源不单独承重。
> 核验状态：✅ 已由官方页面直接确认；⚠️ 官方存在但版本/语义需注明口径；❌ 大纲断言未获官方支持；⏳ 无可用的 S/A 级材料，明确待验证。

## 摘要：Linux IPC 近年变化不是“新增一套通信”，而是把对象逐步 fd 化、可轮询化与策略化

第一，Linux IPC 的长期主线是“一切皆 fd”与统一事件面：pipe、socket、mq、eventfd、signalfd、timerfd、pidfd、epoll fd、io_uring fd 都能进入 `poll/select/epoll`，使进程生命周期、信号、定时器、I/O 完成和普通数据流汇聚到同一事件循环；共享内存本身仍不是 fd 数据流，但 memfd、shmem fd 与密封机制让它也更接近 fd 生命周期托管。[1][2][3]
第二，版本轴上应以“系统调用/特性进入主线”为准，而不是以发行版 glibc 包装或 systemd 支持时间为准。POSIX MQ 是 2.6.6 且依赖 `CONFIG_POSIX_MQUEUE`；epoll 是 2.6；eventfd/signalfd 是 2.6.22；timerfd 是 2.6.25；io_uring 是 5.1；pidfd_open 是 5.3；pidfd_getfd 是 5.6；PIDFD_NONBLOCK 是 5.10；PIDFD_THREAD 与 pidfd 线程信号语义是 6.9。[1][4][5] 大纲所称“pidfd 6.5 增强”未找到官方版本依据，应删除或改成“6.9 线程增强；6.5 待提交级证据后方可列入”。
第三，所谓“Linux 无 IPC 移除级事件”不成立为绝对命题。未发现 SysV/POSIX IPC API 被整体移除，但实际存在两类“受限而非移除”：SysV IPC 与 POSIX MQ 被 IPC namespace 隔离；io_uring 在 Docker/containerd 默认 seccomp 策略下被拦截，并可由 `io_uring_disabled` 系统级关闭。[6][7]
第四，发行版差异主要不是内核 API 差异，而是三层叠加：内核配置与版本、用户态默认组件（glibc/systemd/dbus 实现）、策略配置（seccomp/LSM/命名空间）。银河麒麟的细粒度默认策略未找到可核验的 S/A 级公开材料，本文标为待验证，不用推测填充。

## 一、研究口径：IPC 是“跨执行上下文的可观察状态协调”，不按传统七类穷举

**本文的“穷举”以内核可观察端点为边界，而不是按教科书列出七种经典 IPC。** 只要 Linux 提供独立内核对象、可由 fd/名字/键值/句柄引用，并让两个执行上下文交换数据、事件、权限或同步状态，就纳入 IPC 地图。线程间纯用户态 futex 只有在 `FUTEX_*` 跨进程共享映射时才算 IPC 辅助机制；普通文件、终端、pty、procfs 可作为共享字节载体，但不属于专门 IPC；RDMA、verbs、DRM、V4L2、kdbus（未合并）等不列为核心 IPC。这样既避免把任何可写内存都叫 IPC，也避免漏掉 fd 传递、pidfd、memfd 等现代机制。

### 1.1 L0~L3 分层与打标

| 层级 | 定义 | 本文处理深度 | 成员 |
|---|---|---|---|
| L0 | 共享地址空间/基础同步原语 | L1~L2 | futex（跨进程共享映射时）、原子操作、文件锁 |
| L1 | 经典内核 IPC 数据面 | L3 | pipe/FIFO、SysV msg/sem/shm、POSIX mq/sem/shm、mmap/shmem |
| L2 | fd 化事件与生命周期面 | L3 | signal、eventfd、signalfd、timerfd、pidfd、epoll |
| L3 | 端点/句柄/协议与策略面 | 核心走 L3 | AF_UNIX、SCM_RIGHTS/凭据、AF_INET/TCP/UDP、io_uring、memfd、D-Bus、Binder、namespace/capability/LSM/seccomp/cgroup |

这里的 L3 不是“更高级协议”的价值判断，而是内核耦合、对象关系和策略面更深。例如 epoll 自身不搬运业务数据，但它是统一事件面的核心，因此走 L3；D-Bus/Binder 是用户态协议+内核端点组合，也走 L3。

### 1.2 机制总表

| 机制 | 分层 | 端点/命名 | 数据类型与边界 | 跨机 | epoll | 拷贝/映射路径 | 官方状态 |
|---|---|---|---|---:|---:|---|---|---|
| pipe | L1 | 匿名 fd 对 | 字节流，无边界 | 否 | 是 | 通常 1 次用户→内核页+1 次内核→用户 | 基础、推荐 |
| FIFO | L1 | 路径名 | 字节流 | 否 | 是 | 同 pipe，不经磁盘设备 | 基础 |
| signal | L2 | pid/tgid/pgid+signo | 小通知；实时队列可带值 | 否 | 经 signalfd | 内核信号结构，不承载大数据 | 保留，不建议做数据面 |
| SysV msg | L1 | key_t/ftok→id | 有边界，按 type 选择 | 否 | 否 | 用户↔内核两次拷贝 | 兼容，新设计通常不用 |
| SysV sem | L1 | key→semid+序号 | 计数同步 | 否 | 否 | 无数据面 | 兼容 |
| SysV shm | L1 | key→shmid | 裸共享页 | 否 | 否 | `shmat` 映射，稳态零拷贝 | 兼容 |
| POSIX mq | L1 | `/name`→mqd fd | 有边界+优先级 | 否 | Linux 扩展支持 | 通常两次拷贝 | 2.6.6 起，优于 SysV MQ |
| POSIX sem | L1 | 无名或 `/name` | 计数同步 | 否 | 否 | 无数据面 | 推荐替代 SysV sem |
| POSIX shm | L1 | `/dev/shm/name` | shm fd+mmap | 否 | 非数据面 | 映射，稳态零拷贝 | 推荐 |
| AF_UNIX STREAM | L3 | 路径名/抽象名/未命名 socketpair | 字节流、全双工 | 否 | 是 | 通常拷贝；大块可借助共享页 | 本机通用首选 |
| AF_UNIX DGRAM/SEQPACKET | L3 | 路径/抽象地址 | 数据报/保序报文 | 否 | 是 | 通常两次拷贝 | 推荐 |
| AF_INET TCP/UDP | L3 | IP+端口 | 字节流/数据报 | 是 | 是 | 协议栈拷贝，驱动/卸载另计 | 跨主机标准 |
| SCM_RIGHTS | L3 | AF_UNIX cmsg | fd 句柄，不是复制路径 | 否 | 随 socket | 文件表引用安装，不传文件数据 | 安全敏感 |
| SCM_CREDENTIALS | L3 | AF_UNIX cmsg | pid/uid/gid | 否 | 随 socket | 小结构 | 仅辅助身份，不替代 MAC |
| eventfd | L2 | 匿名 fd | `uint64_t` 计数/事件 | 否 | 是 | 8 字节读写 | 推荐通知 |
| signalfd | L2 | fd+信号掩码 | `signalfd_siginfo` | 否 | 是 | 信号→可读结构 | 推荐替代自管道技巧 |
| timerfd | L2 | 匿名 fd | 到期计数 | 否 | 是 | 8 字节读 | 推荐 |
| memfd | L3 | 匿名文件+seals | 可映射字节 | 否 | fd 可入 epoll但内容访问靠 mmap/RW | 映射零拷贝或常规读写 | 3.17 起 |
| pidfd | L3 | 任务引用 fd | 生命周期/信号句柄 | 否 | 是 | 无业务数据面 | 5.3 起，防 PID 重用 |
| epoll | L3 | epoll fd | 事件就绪集合 | 否 | 可监控 epoll fd | 就绪事件复制到用户数组 | 统一事件面 |
| io_uring | L3 | ring fd | SQE/CQE 请求完成 | 否 | fd 可入 epoll | 共享 ring；数据路径依 opcode | 高性能但受策略限制 |
| D-Bus | L3 | 总线名→对象路径→接口/成员 | 类型化消息 | 可经 transport 但通常本机 | 底层 fd 可 | libdbus/sd-bus 编解码+总线路由 | 桌面/系统服务标准 |
| Binder | L3 | handle/node+binderfs | Parcel/事务 | 否 | 不常规 epoll | 一次事务拷贝传统口径；共享文件描述符/共享内存辅助 | Android 核心，非通用桌面 ABI |
| futex（跨进程） | L0 | 共享内存中的 uaddr | 同步字 | 否 | 不直接 | 用户态快路径；竞争入内核 | 与共享内存配套 |

### 1.3 “穷举”的边界说明

**把 memfd、pidfd、epoll、io_uring 算 IPC，是因为它们改变对象可达性、生命周期或事件汇合，而不是因为它们都传输业务字节。** epoll 是“等待面”；pidfd 传递的是稳定的任务身份与生命周期；memfd 可经 SCM_RIGHTS 在进程间转移共享匿名文件；io_uring 通过共享 SQ/CQ 让用户与内核交换请求完成，也可在进程通过 fd/ring FD 协作时承担控制面。相反，`eventfd` 是纯通知，`signalfd/timerfd` 是传统内核事件 fd 化；它们属于 IPC 基础设施，而非独立跨机协议。

## 二、“一切皆 fd”与 epoll：统一的是就绪语义，不是消息语义

**fd 化把“对象身份、权限、生命周期、等待队列”统一到文件描述表层，但不会抹平不同对象的读写语义。** `pipe` 和 socket 有字节流；AF_UNIX DGRAM/SEQPACKET、POSIX mq 有消息边界；eventfd/timerfd 是 8 字节计数；signalfd 读取结构化信号；pidfd 不可 `read`，只在任务变僵尸时 EPOLLIN、收割后 EPOLLHUP；io_uring fd 可就绪但其主要完成通道是 CQ ring。把 fd 当“同一种对象”会直接导致错误协议设计。

### 2.1 fd 三层对象模型

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

五要素：端点=fd 表项与 `struct file`；协议=各 `file_operations`；生命周期=fd 引用、file 引用、inode/对象引用分层；并发=fd 表锁、file 引用与对象锁；故障=关闭一端只减引用，是否释放取决于另一端与对象引用。

### 2.2 epoll 的 L3 结构

**epoll 并不周期性扫描兴趣表，而是由被监听对象的等待队列在状态变化时把 ready 节点挂入就绪表。** 从用户视角，`epoll_instance` 含兴趣列表与就绪列表；内核实现中兴趣集合通常以红黑树按 fd 组织，并维护事件回调、ready list 与等待队列。`epoll_ctl(ADD)` 建立 epitem 并调用目标 file 的 `poll` 获取初始状态、安装回调；目标状态变化唤醒回调；`epoll_wait` 将 ready 事件复制到用户事件数组，若无事件则调度等待。ET 只在状态边沿通知，LT 只要条件仍成立就重复就绪；EPOLLONESHOT 在投递后禁用，需重新 ARM。[2]

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

五要素：端点=epoll fd；协议=`epoll_ctl/epoll_wait`；生命周期=epoll 实例与 epitem 引用目标 file；并发=多 waiter 对同一 epoll fd，ET 下仅唤醒一个以抑制惊群；故障=目标 fd 关闭自动摘除，但悬空用户态 fd 号复用是逻辑风险。

**epoll 的统一只是“可等待性”的统一。** socket 的 EPOLLIN 表示接收队列非空或半连接等条件；EPOLLOUT 通常长期成立；pidfd EPOLLIN 表示退出为僵尸；eventfd EPOLLIN 表示计数非零；io_uring 的 fd 就绪不等同每个请求完成。可靠设计必须配合非阻塞 I/O、循环读到 EAGAIN、正确处理 EPOLLHUP/ERR/RDHUP。

## 三、经典数据面：pipe、FIFO、消息队列与共享内存

**经典 IPC 的选择不是“谁最快”，而是数据边界、多读多写语义、同步责任和生命周期谁负责。** pipe/FIFO 最简单但只给字节流；消息内核保留边界和优先级；共享内存稳态最快但把一致性、顺序、所有权全部交给应用。

### 3.1 pipe/FIFO：环形 `pipe_buffer` 队列，不是无结构共享内存

| 固定字段 | 结论 |
|---|---|
| API 范式 | `pipe/pipe2` 返回读、写 fd；FIFO 用 `mkfifo`+`open` |
| 命名/发现 | pipe 匿名，靠 fork 继承或 SCM_RIGHTS；FIFO 有路径名 |
| 数据/边界 | 单向字节流，无消息边界；`PIPE_BUF` 内写有原子性要求 |
| 生命周期 | 两端引用归零释放缓冲；读端全关，写产生 SIGPIPE/EPIPE；写端全关，读得 EOF |
| 内核对象 | pipefs inode、`pipe_inode_info`、循环 `pipe_buffer` 数组、等待队列 |
| 拷贝 | 常规 `copy_from_user`→页、`copy_to_user`；splice/tee 可改页引用归属 |
| 阻塞唤醒 | 空读阻塞读等待队列；满写阻塞写等待队列；对端关闭唤醒 |
| 权限 | FIFO 路径走 VFS DAC/能力；pipe fd 传递依赖已有句柄权限 |
| 复杂度/成本 | 实现复杂度低；双 fd 与半关闭状态是维护重点 |
| 可观测 | `ls -l`、`proc/fd`、lsof、bpftrace、perf、`/proc/sys/fs/pipe-*` |
| 攻击面 | FIFO 路径竞争、错误 umask/目录权限、写端不关闭导致读阻塞 |
| 实时/容器 | 有固定 cap 但调度与唤醒仍受 CFS/RT；容器内可用，pipe fs 由内核提供 |

**pipe 的“环形缓冲”不是单一 memcpy 数组。** 现代实现是一组 `pipe_buffer`，每块引用页面并有 offset/len/ops；head/tail 推进，读空后释放或归还页，写满时阻塞。匿名 pipe 与 FIFO 在打开后 I/O 语义相同，区别只是命名与打开方式。FIFO 在文件系统有目录项，但数据不落盘。[8]

### 3.2 System V 与 POSIX 消息队列：优先级层不等于任意键索引

| 维度 | System V msg | POSIX mq |
|---|---|---|
| API | msgget/msgsnd/msgrcv/msgctl | mq_open/send/receive/notify |
| 名称 | ftok(key_t)→IPC id | 以 `/` 起始名称，挂 mqueue fs |
| 选择语义 | 按正 `mtype` 精确选；`msgtyp<0` 按类型升序 | 严格按 priority 高到低，同优先级 FIFO |
| fd/epoll | 无 fd，不能直接 epoll | Linux mqd 是 fd，可 poll/epoll |
| 通知 | 无内建通知 | `mq_notify` 信号或线程 |
| 生命周期 | 显式 IPC_RMID；内核持久直到删除 | unlink 去名，引用归零销毁 |
| 命名空间 | IPC namespace | 2.6.30 起纳入 IPC namespace |
| 背压 | msg_qbytes/msgmnb/msgmax | mq_maxmsg×mq_msgsize 与 mq_bytes |
| 推荐 | 老程序兼容 | 新代码优先，但可移植性需检查 |

POSIX MQ 的可绘结构如下：

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

五要素：端点=mqd；协议=优先级队列；生命周期=name+内核引用；并发=多生产者追加至优先级层、多消费者按优先级与同层时间序取；故障=满队列阻塞/EAGAIN、空队列同理，通知所有者被取代或消息到达后通知是一次性。Linux 历史曾对可配置上限设临时天花板并在后续版本修正，不应把某发行版 sysctl 默认值当 POSIX 固定上限。[9]

**“入出队序号”不是 POSIX 可见 ABI。** 可观察到的保证是同优先级 oldest 优先；内核可用链表顺序、时间戳或内部序号实现，不能把某源码版本的字段名当跨版本契约。多生产者/消费者公平性、唤醒顺序除 POSIX 规定外不应依赖。

### 3.3 共享内存与同步：零拷贝不意味着零成本

SysV `shmget/shmat`、POSIX `shm_open/mmap`、`memfd_create+mmap`、匿名 `mmap(MAP_SHARED|MAP_ANONYMOUS)` 最终都可落到 shmem/tmpfs 类页缓存或匿名共享页。稳态访问没有内核拷贝，但页 fault、TLB shootdown、cache line 迁移、锁/原子争用仍可能比一次小消息更贵。

| 对比 | SysV shm | POSIX shm | memfd |
|---|---|---|---|
| 命名 | key | `/dev/shm` 名称 | 无路径，proc fd 显示 `memfd:` |
| 对象权限 | IPC_PERM | 文件模式 | fd 权限+seals |
| 发现 | ipcs | 文件系统 | 必须传 fd，天然更难被广泛发现 |
| 生命周期 | 显式删除 | shm_unlink | 所有引用释放即回收 |
| 防篡改 | 无内建 | 普通文件权限 | seals 可禁止增长/收缩/写/新写映射 |
| 推荐 | 兼容 | 常用 | 新代码、沙箱与 fd 传递优先 |

memfd 的名称只用于调试，不构成命名空间查找键；未设置 `MFD_ALLOW_SEALING` 时初始为 `F_SEAL_SEAL`。seals 是 inode 属性，只可增加不可移除，适合“写者准备只读共享内存后冻结”协议。MFD_HUGETLB 自 4.14 引入；与 sealing 组合自 4.16。[3]

## 四、信号量、信号与 fd 化通知：同步原语不能承担可靠数据面

**信号量的内核价值是计数与等待队列，信号的价值是异步打断；两者都不应被误用为通用消息通道。** eventfd/signalfd/timerfd/pidfd 的出现，是把这些异步状态改造成可在事件循环中安全汇合的 fd，而不是改变其基础语义。

### 4.1 SysV/POSIX semaphore

SysV sem 是信号量集，支持 `semop` 多操作、UNDO 与复杂权限；POSIX 无名 sem 适合共享内存中的进程/线程，命名 sem 通过 `/dev/shm` 风格名称发现。两者的等待队列在内核，快路径仍可由用户态原子完成。优先级继承依赖具体 mutex/robust 设计，不要泛化到所有 sem。风险包括持有者退出、环境变量伪造名称、权限位宽松、跨 IPC namespace 名称可见性；System V sem 的 IPC_RMID 与 undo 结构在进程退出时有额外成本。

### 4.2 signal 与 signalfd

传统信号以 pending 位图（标准信号不排队）和实时 `sigqueue` 链表为核心；递送发生在内核返回用户态等安全点。权限检查依信号类型、uid、capability（如 `CAP_KILL`）；SIGKILL/SIGSTOP 不能被捕获或经 signalfd 消费。signalfd 应先阻塞信号，再把同一 mask 交给 fd；读取返回 `signalfd_siginfo`。同步产生的 SIGSEGV/SIGFPE 不能可靠经 signalfd 处理。[10]

**合理推断（需验证）：** 某些容器 init 会转发信号并重写进程树语义，应用不应假定 pid 1 的默认信号处置与宿主机相同；这属于用户态 init 行为，不是 signal API 差异。

### 4.3 eventfd/timerfd/pidfd

eventfd 维护内核 `uint64_t`。普通写累加，普通读在非 SEMAPHORE 模式下取走当前值并清零；EFD_SEMAPHORE 每次读 1。计数器接近 `UINT64_MAX-1` 时写阻塞，这是背压而非错误。timerfd 把 hrtimer 到期次数变成 8 字节计数，降低定时器与 poll 循环的竞态。pidfd 则把“任务身份”从可复用 pid_t 变为对象句柄：5.1 出现 `pidfd_send_signal`，5.3 出现 `pidfd_open`，5.6 出现 `pidfd_getfd`，6.9 让单个线程 pidfd 与线程信号范围成为正式语义。[1][4][5][11]

## 五、AF_UNIX、AF_INET 与描述符传递：本机 IPC 的主力不只是“快”

**AF_UNIX 的优势是本机地址、权限、消息边界与 fd/凭据传递的组合；TCP/UDP 的优势是跨主机与成熟协议生态。** 两者接口相似但故障模型完全不同：本地路径权限与 SCM 语义 vs 网络重传、乱序、对端不可达与 TLS/身份认证。

### 5.1 AF_UNIX 三种形态

`SOCK_STREAM` 全双工字节流；`SOCK_DGRAM` 保留边界、无连接；Linux 上可靠且不重排，缓冲满时写阻塞或 `EAGAIN`；仅限本机；`SOCK_SEQPACKET` 保留记录边界且面向连接。地址可以是文件系统路径、以 NUL 开头的抽象命名空间，或 socketpair 无名端点。路径名是发现机制也是攻击面：需使用私有目录、O_NOFOLLOW 检查、正确 umask；抽象名无文件系统权限位，要依赖 `SO_PEERCRED`/SELinux 等。

| 固定字段 | AF_UNIX 结论 |
|---|---|
| 内核对象 | socket、sock、unix_sock、接收队列、sk_buff、等待队列 |
| 拷贝路径 | 常规 send/recv 经内核缓冲拷贝；不经过网卡协议栈 |
| 流控 | STREAM/SEQPACKET 有发送/接收缓冲与背压；DGRAM 满则丢或 EAGAIN |
| 生命周期 | close 减引用；未连接 DGRAM 可继续发送受地址/规则限制 |
| 权限检查点 | bind/connect 路径 DAC；SO_PASSCRED/SCM；LSM socket 权限 |
| 可观测 | ss -xl、lsof、/proc/net/unix、bpftrace、perf |
| 攻击面 | 世界可写路径、抽象名抢占、凭据伪造误解、fd 放大 |

### 5.2 SCM_RIGHTS 与凭据：传递的是内核文件表引用

SCM_RIGHTS 在 AF_UNIX cmsg 中把发送进程的 fd 对应的 `struct file` 引用安装到接收进程 fd 表；接收 fd 号通常不同于发送 fd 号，效果类似 dup 到另一进程。文件偏移量、状态标志等是打开文件描述的共享属性，`FD_CLOEXEC` 不跨传递。权限不是在接收时重新按路径做 open，因此发送方一旦能取得 fd，实质上发生了能力委托。必须限制消息长度、cmsg 数量、接收 fd 上限并及时关闭不需要的 fd。[12]

SCM_CREDENTIALS/SO_PEERCRED 给出 pid/uid/gid，但 pid 可能跨 pidns 映射且发送者可在允许范围内声明凭据；内核会按规则校验，不要把凭据当端到端身份或 LSM 标签。D-Bus 的 EXTERNAL 认证由总线守护进程取对端凭据，比应用自解码 ucred 更完整。[13]

### 5.3 TCP/UDP 跨主机

TCP 是字节流，需应用层 framing、心跳、重连、幂等；UDP 保留数据报边界但不保证可靠、有序。二者都是 IPC 的范围扩展，却不属于“本机 IPC 高性能替代品”。容器端口发布、CNI、iptables/nftables、sidecar 会改变可达性，不应当把 loopback TCP 默认视为比 AF_UNIX 更安全。

## 六、io_uring：双环共享只是控制面，完整执行状态仍在内核

**io_uring 的性能核心不是“取消所有系统调用”，而是用共享 ring 批量减少陷入与完成轮询；它仍执行完整内核权限检查。** SQ/CQ 由 mmap 共享，应用填 SQE、推进尾；内核消费 SQE、产 CQE、推进完成尾。SQ 环存放 SQE 索引数组，SQE 在独立数组；CQ ring 直接存放 CQE。`IORING_SETUP_SQPOLL` 可由内核线程轮询，`IOPOLL` 是块层完成轮询；两者不可混为一谈。

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

五要素：端点=uring fd；协议=SQE/CQE ABI；生命周期=ring mmap、register 资源、exit 取消；并发=用户单生产者与内核消费者模型由内核管理，完成队列可多线程消费但乱序；故障=CQ overflow、SQE 不支持返回 `-EOPNOTSUPP` CQE、任务退出取消、ring fd 关闭。

### 6.1 SQE/CQE 的版本窗口与安全边界

opcode 不是一张静态表：不同内核版本添加、改名或改变 flags；man page 只保证已发布接口，不能把 liburing 的版本当内核支持。使用时应运行时查 `IORING_FEAT_*` 或针对特定 opcode 探测，不按发行版猜。IORING_OP_MSG_RING、provided buffer rings、multishot accept/recv、uring cmd、zcrx 等均需逐版本核验；本文不把未由当前 S/A 页面确认的 opcode 版本写成事实。

**io_uring 被容器默认策略拦截是“受限而非移除”。** Docker 文档明确列出 `io_uring_setup/enter/register` 因可被利用来逃逸容器的漏洞而封锁；上游内核另给 `io_uring_disabled=0/1/2` 与 `io_uring_group`，原话目标为缩小攻击面。[7][14] 技术根因是复杂对象生命周期、跨任务注册、取消/exec 与内核多子系统入口扩大了审查面；替代方案是 epoll+非阻塞 I/O、线程池+同步 I/O、或自定义 seccomp 白名单仅对可信工作负载开放。存量风险是应用把 EPERM 当一般 I/O 错误、回退路径缺失，以及放宽 seccomp 扩大整个容器攻击面。

## 七、D-Bus 与 Binder：结构化 IPC 的差别在路由模型与信任根

**D-Bus 是“总线路由+守护进程策略”的模型，Binder 是“内核对象引用+事务/节点”的模型；二者都不是简单包装过的 AF_UNIX。** D-Bus 适合可发现服务与系统管理，Binder 适合 Android 的组件对象、引用与死亡通知。

### 7.1 D-Bus

地址层次为：唯一总线名 `:1.N` → 周知总线名 `org.example.Service` → 对象路径 `/org/example/Object` → 接口 → 方法/信号/属性。方法调用有 reply serial，可请求无回复；信号发布订阅按规则匹配；总线守护进程维护名称所有权、匹配规则、激活与策略。系统总线面向特权系统服务，会话总线面向每用户桌面会话，二者配置与信任边界不同。

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

五要素：端点=总线连接；协议=D-Bus wire format；生命周期=连接、名称所有权、对象生命由服务自管；并发=消息 serial、沿途队列；故障=名称丢失、服务退出、超时、队列满。认证常用 EXTERNAL，经 SO_PEERCRED 获取对端身份；不建议 DBUS_COOKIE_SHA1。dbus-daemon 是参考实现，dbus-broker 更偏最小路由与 systemd 激活集成；应用通常不应依赖守护进程内部实现细节。[13][15]

IDL/introspection 提供 XML 类型，静态语言可生成 stub；但对象路径不是文件系统路径，总线名也不是 DNS 名。攻击面包括宽松策略、任意服务 Names、路径遍历式对象设计、签名不匹配、拒绝服务大消息；应使用最小 `allow` 规则、限定 UID/SMAC、验证签名与输入。

### 7.2 Binder

Binder 核心对象包括与客户线程本地句柄对应的 handle、服务节点 node、进程 binder_proc、线程 binder_thread 与事务 todo 队列。传输数据通常写入目标进程映射的 buffer；文件描述符可随事务转换。Binder 通过引用计数与死亡通知管理远端生命周期，oneway 调用不等待回复但仍有缓冲与调度背压。binderfs 允许动态创建私有 binder 设备，不同 binderfs 实例相互独立，并可在用户命名空间挂载；这证明 Binder 已受限进入通用内核，但不意味着普通 Linux 桌面把它当稳定跨发行版 IPC ABI。[16]

## 八、命名空间、能力、LSM、seccomp 与 cgroup：决定“能否看见、打开、执行”

**安全机制并不改变 IPC 协议语义，却决定端点能否命名、句柄能否跨边界、系统调用能否进入内核。** 分析容器可用性的正确顺序是：内核是否有能力→用户态是否默认创建/挂载→策略是否允许。

| 边界 | 作用点 | 对 IPC 的影响 |
|---|---|---|
| IPC namespace | SysV id、POSIX MQ、对应 `/proc/sys` | 同名/同 key 在不同 ns 不互通；ns 最后进程退出自动销毁对象 |
| PID namespace | pid_t 映射与 proc | pidfd 所指 `struct pid` 跨 ns 可映射，但用户看到的 pid 不同 |
| mount namespace | FIFO/socket 路径、mqueue、binderfs | 路径存在性与私有挂载不同 |
| network namespace | AF_INET/AF_UNIX 抽象网络栈相关属性 | loopback、端口、netlink 视图隔离；AF_UNIX 路径主要受 mount ns |
| user namespace | uid/gid 能力映射 | DAC 与 capability 是映射后的视图；不要把它等同 MAC |
| capability | kill、shm、ipc_owner、mknod 等 | `CAP_KILL/CAP_IPC_OWNER/CAP_SYS_PTRACE/CAP_DAC_*` 等分点检查 |
| LSM | inode/socket/msg_shm/binder 等 hook | SELinux/AppArmor/BPF LSM 可拒绝即使 DAC 允许 |
| seccomp | syscall 入口 | 阻止 io_uring 等新 syscall，通常返回 EPERM/杀死进程 |
| cgroup | 资源计量与冻结 | 限制内存、CPU、pids；不是 IPC 授权系统 |

IPC namespace 明确隔离 System V IPC，并自 2.6.30 隔离 POSIX MQ；需要 `CONFIG_IPC_NS`。命名空间销毁时对象中内核自动清理，但AF_UNIX的抽象/路径地址与文件系统中 FIFO 还受 mount ns、文件引用影响。[6] pidfd_getfd 受 `PTRACE_MODE_ATTACH_REALCREDS`；pidfd_send_signal 受标准信号权限；io_uring 还受 `io_uring_disabled`。[1][5][14]

## 九、内核版本轴：以“进入主线”为准，发行版支持另列

**版本轴必须区分“内核具备”“libc/用户态包装具备”“发行版默认启用”。** 下表只记录已有 S/A 证据的引入点；未确认的 opcode 与细节不填数。

| 版本 | 特性 | 类型 | 证据与状态 |
|---:|---|---|---|
| 2.6 | epoll_create；epoll 可用 | 内核 API | S，man7 ✅ |
| 2.6.6 | POSIX MQ；需 CONFIG_POSIX_MQUEUE；glibc 2.3.4+ | 内核+用户态 | S/A ✅ |
| 2.6.8 | epoll size 成为忽略提示 | 语义 | S ✅ |
| 2.6.22 | eventfd、signalfd | 内核 API | S ✅ |
| 2.6.25 | timerfd；signalfd siginfo 扩展 | 内核 API | S ✅ |
| 2.6.27 | eventfd2/signalfd4/timerfd flags；epoll_create1 | ABI 扩展 | S ✅ |
| 2.6.30 | POSIX MQ 纳入 IPC namespace | 隔离 | S ✅ |
| 2.6.30 | eventfd EFD_SEMAPHORE | 语义扩展 | S ✅ |
| 3.17 | memfd_create 主线 | 内核 API | S ✅；3.16 曾为若干提案窗口，不作为稳定 ABI |
| 3.5~3.14 | POSIX MQ queues_max 临时上限；3.14 去除 | 回归/修复 | S ✅ |
| 4.14/4.16 | MFD_HUGETLB；与 sealing 组合 | 扩展 | S ✅ |
| 5.1 | io_uring；F_SEAL_FUTURE_WRITE | 内核 API | S/A ✅ |
| 5.3 | pidfd_open | 内核 API | S ✅ |
| 5.6 | pidfd_getfd | 内核 API | S ✅ |
| 5.9+ | pidfd 持续扩展；具体项须逐 syscall/man 核验 | 扩展 | ⏳不以泛称列锚点 |
| 5.10 | PIDFD_NONBLOCK | flag | S ✅ |
| 5.11 | io_uring 等待参数等扩展 | 扩展 | S ⚠️逐 feature 查 |
| 6.9 | PIDFD_THREAD；线程定向信号；pidfs 相关变化 | ABI/实现 | S/A ✅ |
| 6.5 | 大纲所称“pidfd 增强” | 争议项 | ❌未找到官方 S/A 版本依据；不得写成事实 |

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

## 十、发行版支持矩阵：差异主要在默认栈与策略，不是内核 API 分叉

**矩阵中的版本只是代表样本，具体镜像与内核包必须以实际 `uname -r`、内核 config 和运行态策略为准。** “云原生/容器镜像”没有自己的内核，通常共享宿主内核，这一列是镜像用户态+运行策略组合。

| 类别 | 内核/配置（代表口径） | libc/init | D-Bus 实现 | ns/seccomp/LSM 默认 | 容器/云裁剪 | 归因 |
|---|---|---|---|---|---|---|
| Ubuntu 20+ | 20.04 初始 5.4 HWE 可升；MQ、IPC_NS 通常启用 | glibc；systemd | dbus-daemon 默认；部分新版本可选 broker | user ns 受受限制开关影响；Docker 默认 seccomp；AppArmor 强 | cloud image 可移模块与文档 | 内核能力+用户态默认+策略三层 |
| RHEL 8/9/10 | 8=4.18 系列回移；9=5.14 系列；10=6.x 系列，具体以 minor release 为准 | glibc；systemd | dbus-daemon/dbus-broker 随版本与角色；不概括成全系默认 | SELinux enforcing；容器 selinux/seccomp | 内核回移造成“版本号不等于特性缺失” | 回移是最重要的口径修正 |
| CentOS | CentOS Linux 7=3.10、8=4.18；Stream 滚动 | glibc；systemd | 依 Stream 包栈 | SELinux；容器默认策略 | 生命周期模式影响更新，不影响 ABI | CentOS Linux 与 Stream 必须分列 |
| Debian | 11=5.10、12=6.1、13 后续按发行版实际；一般模块化内核 | glibc；systemd | dbus-daemon 常见，broker 非等同默认 | AppArmor 可启用；Docker seccomp | cloud kernel 与通用内核 config 不同 | 发行版包名版本≠内核主线版本 |
| WSL1 | 无 Linux 内核， syscall 翻译层 | 用户态 Linux 发行版；systemd 需配置 | 可运行 D-Bus，但不是原生内核总线 | 没有完整 Linux ns/seccomp/LSM 语义 | 部分 IPC/内核对象不可用 | 必须单列，不可与 WSL2 混报 |
| WSL2 | 微软维护 Linux 内核，版本随更新；config 与桌面内核不同 | 发行版 rootfs；systemd 可配置 | 同 rootfs 包管理 | 支持度依实际 kernel config；虚拟机边界额外存在 | /dev、cgroup、io_uring 等按实际 config | “有 Linux 内核”不等于所有特性开启 |
| 银河麒麟 | 多个桌面/服务器/版本线，常见 4.x/5.x 内核但不可一概而论 | glibc；systemd 常见 | 版本相关 | SELinux/自研安全机制/等保策略可能不同 | 国产生态裁剪 | S/A 级公开矩阵不足；细格⏳待验证 |
| 云原生/容器镜像 | 共享宿主内核；scratch/distroless 无完整用户态 | 常无 systemd；tini 等 init | 常无总线；需显式安装 | RuntimeDefault seccomp；LSM 由宿主/编排决定 | io_uring 默认禁；SysV/POSIX MQ 可能未挂载/未配置 | 镜像不是内核版本，三层归因必须拆开 |

**“发行版可用”判定规则：** 内核主线版本 ≥ 引入点只是必要条件；还要看发行版内核 config（`CONFIG_POSIX_MQUEUE`、`CONFIG_IPC_NS`、`CONFIG_IO_URING` 等）、sysctl、`/dev/mqueue` 挂载、seccomp/LSM 策略、glibc/systemd 是否提供包装。RHEL 的回移、Ubuntu HWE、WSL 自维护内核和容器共享宿主内核，都使“按发行版大版本号断言特性”不可靠。

## 十一、甲型：2.6 前旧 SysV 实现细节（三句话制）

早期 Linux SysV IPC 以 `ipc_ids`、IDR/键值映射和 `kern_ipc_perm` 为核心，消息队列使用内核链表并按 bytes/msg 数限流，信号量集把 undo 结构挂在进程退出路径，共享内存依赖 shmem/swap 与 `vm_area_struct` 映射。旧实现的全局锁粒度、规模阈值和 32 位序号带来可预测性与扩展性问题，设计中应把 `key_t` 冲突、IPC_RMID 延迟回收、sem undo 与 shm 附着计数列为兼容风险。本文不把它们展开到 L3，因为目标基线为 2.6 起；具体旧版本字段与提交历史不在本正文做未经源码核验的断言。

## 十二、乙型“受限而非移除”事件

### 12.1 事件一：SysV IPC 被 IPC namespace 隔离

**时间线→官方原话与理由→根因→替代→存量风险。** 时间线：SysV IPC 是古老 ABI；Linux 陆续加入 namespace，IPC namespace 将其 id 空间与 POSIX MQ（2.6.30）隔离。官方语义是每个 IPC namespace 有自己的 System V identifiers 与 POSIX MQ filesystem，对象对其他 namespace 不可见，namespace 销毁时对象自动销毁；理由是容器需要同内视图隔离，而非废除 API。[6] 技术根因是 SysV 以非路径键值/id 命名，必须在内核 IPC 对象层加入 ns 上下文。替代方案不是寻找另一套 SysV API，而是显式共享：同 ns、AF_UNIX、绑定挂载/共享 fd、D-Bus 等。存量风险是多容器应用误以为 `ftok` 路径相同即可互通、运维把宿主 `ipcs` 当全域视图、容器退出后资源“残留”判断错误。

### 12.2 事件二：io_uring 在容器/seccomp 默认策略下被禁

时间线：5.1 进入主线→后续快速增加 opcode 与注册资源→多起安全研究后 Docker/containerd 默认阻断三个 syscall→内核增加 `io_uring_disabled` sysctl 让管理员收缩攻击面。Docker 官方将 `io_uring_setup/enter/register` 标为因“可被利用来逃逸容器”的漏洞而封锁；内核提交原话称禁用可“shrinks the kernel's attack surface”。[7][14] 根因不是 SQ/CQ ring 本身，而是庞大 opcode 与注册对象生命周期把文件、网络、取消、exec、工作队列等多个内核复杂面暴露给低权限容器。替代方案是 epoll+非阻塞 I/O、线程池同步 I/O、对可信工作负载自定义 seccomp 或设置受控 io_uring group；存量风险是运行时回退缺失、宽容策略连带扩大内核攻击面、不同 Docker/containerd/CRI-O 版本策略不一致。

## 十三、可观测性、选型和维护成本

**可观测性必须覆盖端点、对象、权限与调度四层，只看 `ss` 或 `ipcs` 无法解释阻塞。** pipe/socket 看 fd、队列与等待；共享内存看映射和页；pidfd 看任务状态；策略层看 seccomp/LSM；容器还要跨宿主与容器 ns 对照。

| 目标 | 工具/接口 | 能回答 | 盲区 |
|---|---|---|---|
| fd 与对象 | ls -l /proc/PID/fd、/proc/PID/fdinfo、lsof | fd 类型、flags、目标 | 不显示对象全部内核状态 |
| Unix/TCP | ss、-x/-l/-p、`/proc/net/unix` | 地址、对端、队列摘要 | 不解释应用层协议死锁 |
| SysV | ipcs/ipcrm、`/proc/sysvipc` | id、owner、权限、用量 | IPC ns 视图局部 |
| POSIX MQ | /dev/mqueue、/proc/sys/fs/mqueue | name、attrs | 未挂载时看不见 |
| shm/memfd | /proc/PID/maps、smem、/proc/PID/fdinfo | 映射、seals、尺寸 | 数据一致性需应用追踪 |
| io_uring | proc fdinfo、bpftrace、perf、uring 调试接口 | ring 状态、syscall | opcode 版本差异大 |
| 策略 | getenforce/aa-status、seccomp action、journal | 拒绝原因 | 多层策略可能只报 EPERM |
| 容器 | nsenter、crictl/inspect、宿主 bpftrace | ns 与宿主映射 | 容器工具常隐藏共享内核事实 |

推荐顺序：本机通用控制面优先 AF_UNIX SEQPACKET/STREAM；纯事件优先 eventfd/timerfd；信号进入事件循环用 signalfd；进程生命周期防 PID 重用用 pidfd；大块只读共享用 memfd+seals；复杂服务发现与策略路由用 D-Bus；Android 组件模型用 Binder；跨主机用 TCP/UDP 加明确认证与协议。SysV 三件套、裸 FIFO、signal 作数据面主要留给兼容与传统场景。io_uring 适合经基准与策略验证的高性能 I/O，不应因“零拷贝”标签无条件选用。

## 十四、大纲偏差与修正建议

**以下清单只列会改变结论、版本或选型的偏差；每项都给出可执行的修正。**

| 大纲位置/原断言 | 实际核验 | 修正建议 | 状态 |
|---|---|---|---|
| 0.5/8.3，“pidfd 5.3 起及 6.5/6.9 增强” | man7：pidfd_open 5.3、PIDFD_NONBLOCK 5.10、PIDFD_THREAD 6.9；pidfd_getfd 5.6。未找到 6.5 的 S/A 官方依据 | 改成“5.1 send_signal、5.3 open、5.6 getfd、5.10 NONBLOCK、6.9 THREAD/pidfs”；6.5 删除或标待提交级证据 | ❌ |
| 9，第 6 条“Linux 无移除级事件” | 未发现整体移除，但 IPC namespace 隔离、io_uring 默认 seccomp 禁用、sysctl 禁用均真实存在 | 改为“未发现经典 API 整体移除；存在隔离、默认禁用与系统级关闭” | ❌ |
| 10.1 选样口径 | 以发行版大版本推断内核特性不可靠；CentOS Linux/Stream、WSL1/2、容器镜像与宿主内核混用会造成错误 | 每个样本拆“内核版本+config+libc+init+总线+策略”，WSL 分两层，容器标共享宿主内核 | ⚠️ |
| 13.3.1 MQ 译名/简介 | “消息队列”需区分 System V msg 与 POSIX mq；不能统称优先级队列或类型队列 | SysV=类型选择消息；POSIX=优先级消息且 Linux mqd 为 fd | ⚠️ |
| 13.3.1 SysV IPC 简介 | 三件套不是“共享内存通信三种方式”，sem 不传数据；key 不是文件名 | 改为 msg/sem/shm 三类内核 IPC 对象；key_t 经 ftok/IPC_PRIVATE，受 IPC ns 隔离 | ⚠️ |
| 13.3.1 SCM_RIGHTS | 常误称为“传递文件”或复制 fd | 改为“经 AF_UNIX cmsg 传递打开文件描述引用，接收端安装新 fd 号；等同能力委托” | ⚠️ |
| 13.3.1 io_uring | “完全零拷贝/无系统调用”错误 | 改为“共享 SQ/CQ 控制面，减少陷入；数据路径按 opcode，仍受权限与 seccomp” | ⚠️ |
| 13.3.1 pidfd | 不能只写“PID 文件描述符” | 改为“对 struct pid/task 的稳定对象句柄；可信号、等待、getfd；6.9 可指单线程” | ⚠️ |
| 13.3.1 memfd | 不能等同 tmpfs 文件或匿名 mmap 任一单项 | 改为“RAM-backed 匿名文件 fd，可 mmap、sealing、fork/exec/SCM_RIGHTS 传递” | ⚠️ |
| 13.3.1 LSM | 不是单一模块总开关 | 改为“LSM hook 框架；SELinux/AppArmor/BPF LSM 等实施 MAC，叠加 DAC/capability” | ⚠️ |
| 13.3.1 seccomp | 不是容器沙箱全部 | 改为“按 syscall+args 过滤的 BPF 机制；无法替代 namespace、capability、LSM” | ⚠️ |
| 12.2.3 `https://man7.org/linux/man-pages/man7/*.html` | 当前 man7 是规范入口；具体页面会随 man-pages 版本更新 | 保留域名，但报告记录访问日期与 man-pages tarball 版本 | ✅ |
| 12.2.3 `https://www.kernel.org/doc/Documentation/` | 旧路径历史上可用；现代文档已迁至 docs 体系 | 不把旧路径当唯一链接；同时给 kernel.org/doc/html/latest 与具体 `.html` 页面 | ⚠️ |
| 12.2.3 `https://kernel.org/doc/html/latest/` | 可用为现代文档入口，但“latest”会漂移，不适合可复现引用 | 正式调研正文可用；最终报告应补内核 tag/稳定链接与访问日期 | ⚠️ |
| 12.2.3 各 man2/man7 推断链接（pipe.7、mq_overview.7、unix.7、epoll.7、pidfd_* 等） | man7 的页面命名规则稳定；本次已直接验证 pidfd、epoll、mq、ipc_namespaces 等关键页 | 逐格保留本文引用来源 URL，不用检索结果中的镜像站替代 S 级 man7 | ✅ |
| 大纲把 Binder 当作所有 Linux 通用 IPC | 主线有 binderfs/Binder 驱动，但接口与策略偏 Android，非桌面通用稳定 ABI | 标为“内核具备、发行版策略启用”，不可按 glibc POSIX 同等可移植 | ⚠️ |
| 大纲把 D-Bus 当内核 IPC | D-Bus 协议与守护进程是用户态；内核只提供 AF_UNIX、creds、LSM 等基础 | 分层写“用户态总线协议+内核传输端点” | ⚠️ |

## 十五、结论与后续验证任务

**Linux IPC 的现代演进可概括为“对象 fd 化、等待统一、策略限制加强”，而不是旧机制被新机制替换。** 新项目若需要本机请求/响应，AF_UNIX 通常比 SysV msg 更通用；事件通知用 eventfd/timerfd，信号进入主循环用 signalfd，任务引用用 pidfd；大块共享数据用 memfd+seals 或 POSIX shm，并显式设计所有权、版本与一致性。io_uring 是性能基础设施而非通用 IPC 替代品，其容器可用性必须作为部署契约验证。

需要后续在最终报告中继续核验的项目：截至 2026-12-22 当前最新稳定内核小版本号；io_uring 各 opcode 的完整版本表；银河麒麟各版本的内核 config、dbus-broker/daemon 与 LSM 默认策略；CentOS Stream 与 RHEL minor release 的特性回移对照；大纲 12.2.3 原始 URL 清单若与本文引用的标准 man7 URL 不同，应在最终加工时逐条做 HTTP 状态与内容哈希记录。

## 引用来源

[1] https://man7.org/linux/man-pages/man2/pidfd_open.2.html
> “PIDFD_NONBLOCK (since Linux 5.10)… PIDFD_THREAD (since Linux 6.9)… HISTORY Linux 5.3.”

[2] https://man7.org/linux/man-pages/man7/epoll.7.html
> “The central concept… is the epoll instance… a container for… interest list… [and] ready list.”

[3] https://man7.org/linux/man-pages/man2/memfd_create.2.html
> “memfd_create() creates an anonymous file… it lives in RAM and has a volatile backing storage.”

[4] https://man7.org/linux/man-pages/man2/pidfd_send_signal.2.html
> “The pidfd_send_signal() system call allows the avoidance of race conditions… such as… kill(2).”

[5] https://man7.org/linux/man-pages/man2/pidfd_getfd.2.html
> “Permission… is governed by… PTRACE_MODE_ATTACH_REALCREDS… HISTORY Linux 5.6.”

[6] https://man7.org/linux/man-pages/man7/ipc_namespaces.7.html
> “IPC namespaces isolate… System V IPC objects and… (since Linux 2.6.30) POSIX message queues.”

[7] https://docs.docker.com/engine/security/seccomp/
> “io_uring_enter… io_uring_register… io_uring_setup… Blocked due to security vulnerabilities that can be exploited to break out of containers.”

[8] https://man7.org/linux/man-pages/man7/pipe.7.html
> “Pipes and FIFOs… provide a unidirectional interprocess communication channel… byte stream… no… message boundaries.”

[9] https://man7.org/tlpi/download/TLPI-52-POSIX_Message_Queues.pdf
> “required implementation support was added in kernel 2.6.6… CONFIG_POSIX_MQUEUE… glibc 2.3.4 or later.”

[10] https://man7.org/linux/man-pages/man2/signalfd.2.html
> “signalfd() Linux 2.6.22… signalfd4() Linux 2.6.27.”

[11] https://man7.org/linux/man-pages/man2/timerfd_create.2.html
> “timerfd_create() creates a timer object… file descriptor may be monitored by… epoll(7).”

[12] https://man7.org/linux/man-pages/man7/unix.7.html
> “UNIX domain sockets support passing file descriptors or process credentials to other processes using ancillary data.”

[13] https://dbus.freedesktop.org/doc/dbus-daemon.1.html
> “On non-Windows… allowing only the EXTERNAL authentication mechanism is strongly recommended.”

[14] https://git.kernel.org/torvalds/c/76d3ccecfa186af3120e206d62f03db1a94a535f
> “Prevents all processes from creating new io_uring instances. Enabling this shrinks the kernel's attack surface.”

[15] https://specifications.freedesktop.org/desktop-entry-spec/latest/ar01s08.html
> “Applications that support being launched by D-Bus must implement… [the] interface.”

[16] https://docs.kernel.org/admin-guide/binderfs.html
> “Binder devices located in a new binderfs instance are independent… Mounting… can be mounted in user namespaces.”

[17] https://git.kernel.org/pub/scm/linux/kernel/git/netdev/net-next.git/commit/?id=b5683a37c881e2e08065f1670086e281430ee19f
> “This introduces a new PIDFD_THREAD flag for pidfd_open()… refers to a specific thread.”

---

## 图组（本档 26 张，编号与关键标注要素）

> 单图标注 5 要素：内核对象、拷贝次数、阻塞/唤醒点、权限检查点、生命周期；跨语法同义规则见《三大系统IPC原理对比专题报告.md》§制图规范。

### L1 主流程图

#### G-L-L1-01｜pipe / FIFO｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=pipe_inode_info 与 pipe_buffer 环；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=缓冲空/满进入等待队列、SIGPIPE；权限检查点=open 时 mode/uid/gid；生命周期=最后 close 后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["有血缘进程字节流"]
  end
  subgraph S1["L1 接口层"]
    A["写端"]
    B["读端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：继承 fd 或 FIFO 文件系统路径"]
    CK["权限检查点：open 时 mode/uid/gid"]
    KO["内核对象：pipe_inode_info 与 pipe_buffer 环"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：环形缓冲（默认 16 页）"]
    WK["阻塞/唤醒点：缓冲空/满进入等待队列、SIGPIPE"]
    LF["生命周期：最后 close 后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户↔内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-01｜pipe / FIFO｜消息形态：字节流，无消息边界｜范式：结构化"]
```

#### G-L-L1-02｜signal / signalfd｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=待处理信号位图与 siginfo 队列；拷贝次数=仅控制信息，无业务数据拷贝；阻塞/唤醒点=信号递送打断或 signalfd 可读唤醒；权限检查点=kill 权限与 PID namespace；生命周期=随进程或 signalfd 关闭

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["异步事件通知"]
  end
  subgraph S1["L1 接口层"]
    A["发送进程"]
    B["接收进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：PID / 进程组 / signalfd 读就绪"]
    CK["权限检查点：kill 权限与 PID namespace"]
    KO["内核对象：待处理信号位图与 siginfo 队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：sigpending 队列（标准信号不排队）"]
    WK["阻塞/唤醒点：信号递送打断或 signalfd 可读唤醒"]
    LF["生命周期：随进程或 signalfd 关闭"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：仅控制信息，无业务数据拷贝"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-02｜signal / signalfd｜消息形态：异步编号事件｜范式：结构化"]
```

#### G-L-L1-03｜System V IPC 三件套｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=kern_ipc_perm + msg/shm/sem 对象；拷贝次数=2 次（msgsnd/msgrcv 经内核）；阻塞/唤醒点=msgrcv/semop 阻塞与唤醒；权限检查点=msgget/shmget/semget 时 mode/uid/gid；生命周期=内核持久，需 IPC_RMID 或 ns 销毁

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["传统键值对象通信"]
  end
  subgraph S1["L1 接口层"]
    A["生产者"]
    B["消费者"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：key_t/ftok 与 IPC 标识符"]
    CK["权限检查点：msgget/shmget/semget 时 mode/uid/gid"]
    KO["内核对象：kern_ipc_perm + msg/shm/sem 对象"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：消息链表 / 信号量等待队列"]
    WK["阻塞/唤醒点：msgrcv/semop 阻塞与唤醒"]
    LF["生命周期：内核持久，需 IPC_RMID 或 ns 销毁"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（msgsnd/msgrcv 经内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-03｜System V IPC 三件套｜消息形态：类型化消息 / 计数同步 / 共享区｜范式：结构化"]
```

#### G-L-L1-04｜POSIX IPC 三件套｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=mqd_t / shm 文件对象 / sem_t；拷贝次数=2 次（消息经内核）；阻塞/唤醒点=mq_receive/mq_timedsend 阻塞与 mq_notify；权限检查点=mq_open/shm_open 的 mode 与挂载；生命周期=mq_unlink/shm_unlink 后回收；未 unlink 内核持久

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["斜杠命名可 unlink 通信"]
  end
  subgraph S1["L1 接口层"]
    A["生产者"]
    B["消费者"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：/somename 与 /dev/mqueue、/dev/shm"]
    CK["权限检查点：mq_open/shm_open 的 mode 与挂载"]
    KO["内核对象：mqd_t / shm 文件对象 / sem_t"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：优先级消息链表（mq_maxmsg）"]
    WK["阻塞/唤醒点：mq_receive/mq_timedsend 阻塞与 mq_notify"]
    LF["生命周期：mq_unlink/shm_unlink 后回收；未 unlink 内核持久"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（消息经内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-04｜POSIX IPC 三件套｜消息形态：优先级结构化消息 / 共享区 / 信号量｜范式：结构化"]
```

#### G-L-L1-05｜AF_UNIX 本机套接字｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=socket / sock 与 skb 接收队列；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=recv 阻塞、epoll 就绪唤醒；权限检查点=路径权限位或 SO_PEERCRED；生命周期=最后 close 后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["本机通用请求响应"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：文件系统路径或 abstract 命名空间"]
    CK["权限检查点：路径权限位或 SO_PEERCRED"]
    KO["内核对象：socket / sock 与 skb 接收队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：SOCK_STREAM/SEQPACKET/DGRAM 接收队列"]
    WK["阻塞/唤醒点：recv 阻塞、epoll 就绪唤醒"]
    LF["生命周期：最后 close 后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户↔内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-05｜AF_UNIX 本机套接字｜消息形态：字节流或保留边界消息｜范式：结构化"]
```

#### G-L-L1-06｜AF_INET / TCP / UDP｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=socket 与协议栈队列；拷贝次数=2 次（用户↔内核）+ 网卡 DMA；阻塞/唤醒点=阻塞 recv / epoll / 超时重传；权限检查点=iptables/nftables、LSM 与端口权限；生命周期=close 后引用计数回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["跨主机通信"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：IP 地址与端口、DNS 名"]
    CK["权限检查点：iptables/nftables、LSM 与端口权限"]
    KO["内核对象：socket 与协议栈队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：发送/接收缓冲与重传队列"]
    WK["阻塞/唤醒点：阻塞 recv / epoll / 超时重传"]
    LF["生命周期：close 后引用计数回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户↔内核）+ 网卡 DMA"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-06｜AF_INET / TCP / UDP｜消息形态：字节流或数据报｜范式：结构化"]
```

#### G-L-L1-07｜SCM_RIGHTS / 对端凭据｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=cmsg 附属数据与打开文件描述引用；拷贝次数=0 次数据拷贝（传 fd 引用）；阻塞/唤醒点=recvmsg 等待附属数据到达；权限检查点=SO_PASSCRED / 内核生成 SO_PEERCRED；生命周期=新 fd 安装后独立引用计数

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["能力委托与身份传递"]
  end
  subgraph S1["L1 接口层"]
    A["发送进程"]
    B["接收进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：已建立的 AF_UNIX 连接"]
    CK["权限检查点：SO_PASSCRED / 内核生成 SO_PEERCRED"]
    KO["内核对象：cmsg 附属数据与打开文件描述引用"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：控制消息缓冲"]
    WK["阻塞/唤醒点：recvmsg 等待附属数据到达"]
    LF["生命周期：新 fd 安装后独立引用计数"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：0 次数据拷贝（传 fd 引用）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-07｜SCM_RIGHTS / 对端凭据｜消息形态：线外描述符（能力委托）｜范式：结构化"]
```

#### G-L-L1-08｜eventfd / timerfd｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=eventfd 8 字节计数器 / timerfd 定时器对象；拷贝次数=8 字节控制信息；阻塞/唤醒点=epoll 可读唤醒 / read 阻塞；权限检查点=fd 传递时即完成能力转移；生命周期=close 后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["事件计数与定时通知"]
  end
  subgraph S1["L1 接口层"]
    A["写进程"]
    B["读进程/事件循环"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：fd（可经 SCM_RIGHTS 传递）"]
    CK["权限检查点：fd 传递时即完成能力转移"]
    KO["内核对象：eventfd 8 字节计数器 / timerfd 定时器对象"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：计数器与等待队列"]
    WK["阻塞/唤醒点：epoll 可读唤醒 / read 阻塞"]
    LF["生命周期：close 后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：8 字节控制信息"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-08｜eventfd / timerfd｜消息形态：计数器事件｜范式：结构化"]
```

#### G-L-L1-09｜memfd｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=匿名 inode + shmem 页 + seals；拷贝次数=0 次数据拷贝；阻塞/唤醒点=无内置阻塞，另配 futex/eventfd；权限检查点=sealing 与 fd 传递时的能力；生命周期=fd 引用计数与文件页回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["匿名内存文件共享"]
  end
  subgraph S1["L1 接口层"]
    A["创建/写入进程"]
    B["映射进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：无名字，经 SCM_RIGHTS 或 fork 传递 fd"]
    CK["权限检查点：sealing 与 fd 传递时的能力"]
    KO["内核对象：匿名 inode + shmem 页 + seals"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：无队列，页映射"]
    WK["阻塞/唤醒点：无内置阻塞，另配 futex/eventfd"]
    LF["生命周期：fd 引用计数与文件页回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：0 次数据拷贝"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-09｜memfd｜消息形态：共享区无边界｜范式：结构化"]
```

#### G-L-L1-10｜pidfd｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=struct pid 与匿名 inode；拷贝次数=仅控制信息；阻塞/唤醒点=poll/waitid 阻塞至进程退出；权限检查点=pidfd 能力 + ptrace 访问模式；生命周期=fd 关闭后释放 pid 引用

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["稳定进程引用"]
  end
  subgraph S1["L1 接口层"]
    A["控制方"]
    B["被引用进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：PID 经 pidfd_open 转为 fd"]
    CK["权限检查点：pidfd 能力 + ptrace 访问模式"]
    KO["内核对象：struct pid 与匿名 inode"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：无消息队列，可 poll 退出事件"]
    WK["阻塞/唤醒点：poll/waitid 阻塞至进程退出"]
    LF["生命周期：fd 关闭后释放 pid 引用"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：仅控制信息"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-10｜pidfd｜消息形态：进程生命周期事件｜范式：结构化"]
```

#### G-L-L1-11｜io_uring｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=SQ/CQ 共享环、SQE/CQE 数组；拷贝次数=0 次控制面拷贝；数据面按 opcode；阻塞/唤醒点=io_uring_enter 等待或 SQPOLL 唤醒；权限检查点=setup 时权限与 seccomp 过滤；生命周期=fd 关闭、环解除映射后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["高性能异步提交与本机消息环"]
  end
  subgraph S1["L1 接口层"]
    A["应用提交方"]
    B["内核消费/完成方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：io_uring_setup 返回的 fd"]
    CK["权限检查点：setup 时权限与 seccomp 过滤"]
    KO["内核对象：SQ/CQ 共享环、SQE/CQE 数组"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：SQ 环 / CQ 环（共享映射）"]
    WK["阻塞/唤醒点：io_uring_enter 等待或 SQPOLL 唤醒"]
    LF["生命周期：fd 关闭、环解除映射后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：0 次控制面拷贝；数据面按 opcode"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-11｜io_uring｜消息形态：SQE/CQE 结构化条目｜范式：结构化"]
```

#### G-L-L1-12｜D-Bus｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=总线守护进程与 AF_UNIX 传输；拷贝次数=2 次（客户端→总线→服务端）；阻塞/唤醒点=方法调用等待回复、信号投递唤醒；权限检查点=策略文件、polkit 与 SASL/EXTERNAL 认证；生命周期=总线名释放与连接断开

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["桌面会话与系统服务总线"]
  end
  subgraph S1["L1 接口层"]
    A["客户端连接"]
    B["服务连接"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：总线名 + 对象路径 + 接口/方法名"]
    CK["权限检查点：策略文件、polkit 与 SASL/EXTERNAL 认证"]
    KO["内核对象：总线守护进程与 AF_UNIX 传输"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：连接入站/出站消息链表"]
    WK["阻塞/唤醒点：方法调用等待回复、信号投递唤醒"]
    LF["生命周期：总线名释放与连接断开"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（客户端→总线→服务端）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-12｜D-Bus｜消息形态：结构化消息（方法/信号/回复）｜范式：结构化"]
```

#### G-L-L1-13｜Binder｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=binder_node / binder_ref / 事务栈；拷贝次数=1 次（一次拷贝 + 映射）；阻塞/唤醒点=binder_thread_read 阻塞唤醒；权限检查点=驱动层 selinux 与句柄权限；生命周期=引用计数与节点回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["事务式对象引用 IPC"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：Service Manager 句柄名与 binder 引用"]
    CK["权限检查点：驱动层 selinux 与句柄权限"]
    KO["内核对象：binder_node / binder_ref / 事务栈"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：todo 队列与事务缓冲"]
    WK["阻塞/唤醒点：binder_thread_read 阻塞唤醒"]
    LF["生命周期：引用计数与节点回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：1 次（一次拷贝 + 映射）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-L-L1-13｜Binder｜消息形态：事务 + 对象引用/句柄/fd｜范式：结构化"]
```

### L2 消息队列图

#### G-L-L2-01｜System V 消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=kern_ipc_perm + msg_queue；拷贝次数=2 次（msgsnd/msgrcv）；阻塞/唤醒点=msgrcv 阻塞与 msgsnd 唤醒；权限检查点=IPC namespace + mode/uid/gid；生命周期=内核持久，IPC_RMID 或 ns 销毁

```dot
digraph G_L_L2_01 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-01｜System V 消息队列｜范式：结构化｜拷贝次数：2 次（msgsnd/msgrcv）｜生命周期：内核持久，IPC_RMID 或 ns 销毁";
  subgraph cluster_perm {
    label="权限域/命名空间：IPC namespace + mode/uid/gid"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：kern_ipc_perm + msg_queue"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|类型层 type=1|msg#11|状态:待收}"];
    q1 [label="{槽位1|类型层 type=1|msg#12|状态:待收}"];
    q2 [label="{槽位2|类型层 type=2|msg#13|状态:待收}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nIPC namespace + mode/uid/gid"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：msgmnb/msgmni 字节与条数上限"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：msgrcv 阻塞与 msgsnd 唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  P1 [shape=box,style=filled,fillcolor="#dbe9ff",label="P1\n(生产者)"];
  P2 [shape=box,style=filled,fillcolor="#dbe9ff",label="P2\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  C1 [shape=box,style=filled,fillcolor="#dff5df",label="C1\n(消费者)"];
  C2 [shape=box,style=filled,fillcolor="#dff5df",label="C2\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  P1 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  P2 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> C1 [label="出队(拷贝2)",lhead="cluster_cons"];
  qlast -> C2 [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-L-L2-02｜POSIX 消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=mqueue_inode_info + /dev/mqueue；拷贝次数=2 次（mq_send/mq_receive）；阻塞/唤醒点=mq_receive 阻塞与 mq_notify 唤醒；权限检查点=斜杠名 + IPC namespace + mode；生命周期=mq_unlink 后回收；未删则内核持久

```dot
digraph G_L_L2_02 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-02｜POSIX 消息队列｜范式：结构化｜拷贝次数：2 次（mq_send/mq_receive）｜生命周期：mq_unlink 后回收；未删则内核持久";
  subgraph cluster_perm {
    label="权限域/命名空间：斜杠名 + IPC namespace + mode"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：mqueue_inode_info + /dev/mqueue"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 prio 31|msg#21|状态:待收}"];
    q1 [label="{槽位1|优先级层 prio 10|msg#22|状态:待收}"];
    q2 [label="{槽位2|优先级层 prio 0|msg#23|状态:待收}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\n斜杠名 + IPC namespace + mode"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：mq_maxmsg 与 /proc/sys/fs/mqueue"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：mq_receive 阻塞与 mq_notify 唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  P1 [shape=box,style=filled,fillcolor="#dbe9ff",label="P1\n(生产者)"];
  P2 [shape=box,style=filled,fillcolor="#dbe9ff",label="P2\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  C1 [shape=box,style=filled,fillcolor="#dff5df",label="C1\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  P1 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  P2 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> C1 [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-L-L2-03｜io_uring SQ/CQ 双环｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=io_ring_ctx + 共享环页；拷贝次数=0 次控制面拷贝；数据面按 opcode；阻塞/唤醒点=io_uring_enter 等待与 SQPOLL 唤醒；权限检查点=setup fd + seccomp/LSM 策略域；生命周期=fd 关闭、环解除映射回收

```dot
digraph G_L_L2_03 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-03｜io_uring SQ/CQ 双环｜范式：结构化｜拷贝次数：0 次控制面拷贝；数据面按 opcode｜生命周期：fd 关闭、环解除映射回收";
  subgraph cluster_perm {
    label="权限域/命名空间：setup fd + seccomp/LSM 策略域"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：io_ring_ctx + 共享环页"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 SQ|msg#SQE#1|状态:待消费}"];
    q1 [label="{槽位1|优先级层 SQ|msg#SQE#2|状态:待消费}"];
    q2 [label="{槽位2|优先级层 CQ|msg#CQE#1|状态:已完成}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nsetup fd + seccomp/LSM 策略域"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：SQ/CQ entries 固定容量"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：io_uring_enter 等待与 SQPOLL 唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  App [shape=box,style=filled,fillcolor="#dbe9ff",label="App\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Kernel [shape=box,style=filled,fillcolor="#dff5df",label="Kernel\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  App -> q0 [label="写 SQE(共享环, 0 拷贝)",ltail="cluster_prod"];
  qlast -> Kernel [label="读 CQE(共享环, 0 拷贝)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-L-L2-04｜D-Bus 总线消息转发队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=总线守护进程连接对象；拷贝次数=2 次（客户端→总线→服务端）；阻塞/唤醒点=方法调用等待回复、信号投递唤醒；权限检查点=总线策略 + polkit + 认证上下文；生命周期=总线名释放与连接断开

```dot
digraph G_L_L2_04 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-04｜D-Bus 总线消息转发队列｜范式：结构化｜拷贝次数：2 次（客户端→总线→服务端）｜生命周期：总线名释放与连接断开";
  subgraph cluster_perm {
    label="权限域/命名空间：总线策略 + polkit + 认证上下文"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：总线守护进程连接对象"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 method|msg#31|状态:待路由}"];
    q1 [label="{槽位1|优先级层 signal|msg#32|状态:待广播}"];
    q2 [label="{槽位2|优先级层 reply|msg#33|状态:待回复}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\n总线策略 + polkit + 认证上下文"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：连接消息队列与匹配规则"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：方法调用等待回复、信号投递唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  ClientA [shape=box,style=filled,fillcolor="#dbe9ff",label="ClientA\n(生产者)"];
  ClientB [shape=box,style=filled,fillcolor="#dbe9ff",label="ClientB\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Service [shape=box,style=filled,fillcolor="#dff5df",label="Service\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  ClientA -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  ClientB -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> Service [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-L-L2-05｜eventfd / signalfd 事件计数队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=eventfd 计数器 / signalfd 信号队列；拷贝次数=8 字节控制信息；阻塞/唤醒点=epoll 就绪唤醒 / read 阻塞；权限检查点=fd 能力 + epoll 兴趣列表；生命周期=fd close 后回收

```dot
digraph G_L_L2_05 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-05｜eventfd / signalfd 事件计数队列｜范式：结构化｜拷贝次数：8 字节控制信息｜生命周期：fd close 后回收";
  subgraph cluster_perm {
    label="权限域/命名空间：fd 能力 + epoll 兴趣列表"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：eventfd 计数器 / signalfd 信号队列"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 cnt|msg#8B|状态:可读}"];
    q1 [label="{槽位1|优先级层 cnt|msg#+1|状态:待累加}"];
    q2 [label="{槽位2|优先级层 sig|msg#SIG#|状态:待读}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nfd 能力 + epoll 兴趣列表"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：uint64 计数器上限与信号排队语义"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：epoll 就绪唤醒 / read 阻塞"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  Writer [shape=box,style=filled,fillcolor="#dbe9ff",label="Writer\n(生产者)"];
  Kernel [shape=box,style=filled,fillcolor="#dbe9ff",label="Kernel\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  EventLoop [shape=box,style=filled,fillcolor="#dff5df",label="EventLoop\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  Writer -> q0 [label="写 8B(累加)",ltail="cluster_prod"];
  Kernel -> q0 [label="写 8B(信号排队)",ltail="cluster_prod"];
  qlast -> EventLoop [label="读 8B",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-L-L2-06｜Binder 事务 todo 队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=binder_proc / binder_thread / binder_node；拷贝次数=1 次拷贝 + 目标进程映射；阻塞/唤醒点=binder_thread_read 阻塞唤醒；权限检查点=Service Manager 句柄 + selinux 策略；生命周期=引用计数与节点回收

```dot
digraph G_L_L2_06 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L2-06｜Binder 事务 todo 队列｜范式：结构化｜拷贝次数：1 次拷贝 + 目标进程映射｜生命周期：引用计数与节点回收";
  subgraph cluster_perm {
    label="权限域/命名空间：Service Manager 句柄 + selinux 策略"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：binder_proc / binder_thread / binder_node"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 BC|msg#41|状态:待处理}"];
    q1 [label="{槽位1|优先级层 BR|msg#42|状态:待回复}"];
    q2 [label="{槽位2|优先级层 fd|msg#43|状态:待安装}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nService Manager 句柄 + selinux 策略"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：事务栈与 mmap 缓冲上限"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：binder_thread_read 阻塞唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  Client [shape=box,style=filled,fillcolor="#dbe9ff",label="Client\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Server [shape=box,style=filled,fillcolor="#dff5df",label="Server\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  Client -> q0 [label="一次事务拷贝",ltail="cluster_prod"];
  qlast -> Server [label="映射区读取",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

### L3 内核层

#### G-L-L3-01｜fd 三层对象模型｜语法 `mermaid`｜范式 `结构化`

关键标注要素：

```mermaid
stateDiagram-v2
  direction LR
  [*] --> FdInstalled : 进程 fd 表整数索引
  FdInstalled --> OpenFileDesc : 指向打开文件描述（共享 flags/offset）
  OpenFileDesc --> InodeBacked : 指向内核文件对象/pipe/socket
  InodeBacked --> Closed : close() 引用计数减一
  Closed --> [*]
  note right of FdInstalled
    图 G-L-L3-01｜fd 三层对象模型
    内核对象：fd 表 / file 结构 / inode 或匿名 inode
    拷贝次数：0 次（fd 传递只复制引用）
    权限检查点：open 时 mode/uid/gid 与 LSM
    生命周期：引用计数归零回收
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-L-L3-02｜pipe_buffer 环形队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：环形缓冲槽位与生产消费序号需 record/rank 原生表达；按 11.3 第 1 行切 Graphviz

关键标注要素：内核对象=pipe_inode_info + pipe_buffer 环；拷贝次数=2 次（splice/vmsplice 可降为页引用）；阻塞/唤醒点=空/满等待队列；权限检查点=open 时；生命周期=最后 close

```dot
digraph G_L_L3_02 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L3-02｜pipe_buffer 环形队列｜范式：结构化｜拷贝次数：2 次";
  subgraph cluster_pipe { label="内核对象：pipe_inode_info（有界环形缓冲）"; color="#36c";
    node [shape=record];
    b0 [label="{pipe_buffer[0]|page 引用|offset/len|ops}"];
    b1 [label="{pipe_buffer[1]|page 引用|offset/len|ops}"];
    b2 [label="{pipe_buffer[2]|page 引用|offset/len|ops}"];
    b3 [label="{pipe_buffer[3..15]|空闲槽位}"];
    b0 -> b1 -> b2 -> b3 [style=dotted,label="head/tail 循环"];
  }
  subgraph cluster_proc { label="拷贝路径与阻塞/唤醒点"; style=dashed; color="#c33";
    w [shape=box,label="write(): 拷贝1 用户→内核页"];
    r [shape=box,label="read(): 拷贝2 内核→用户"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="空/满等待队列 + SIGPIPE/唤醒"];
    lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：最后 close 回收"];
    ck [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：open 时 mode/uid/gid；PIPE_BUF 原子性"];
  }
  w -> b0; b2 -> r; w -> wq; r -> wq; ck -> w; wq -> lf;
}
```

#### G-L-L3-03｜epoll 就绪队列与等待链｜语法 `mermaid`｜范式 `结构化`

关键标注要素：

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Interest : epoll_ctl 加入兴趣列表(红黑树)
  Interest --> Ready : 回调把 fd 挂入就绪链表 rdllist
  Ready --> Delivered : epoll_wait 返回就绪事件
  Delivered --> Removed : EPOLL_CTL_DEL 或 fd 关闭
  Removed --> [*]
  note right of Interest
    图 G-L-L3-03｜epoll 就绪队列与等待链
    内核对象：eventpoll / epitem / rdllist / 等待队列
    拷贝次数：仅事件元数据拷贝
    权限检查点：fd 打开时权限检查
    生命周期：epoll fd 关闭后回收
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-L-L3-04｜ipc_namespace 与 SysV/POSIX IPC 隔离｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：命名空间包含关系与对象隔离需 cluster/compound；按 11.3 第 5 行切 Graphviz

关键标注要素：内核对象=ipc_namespace + kern_ipc_perm 数组 + mqueue fs；拷贝次数=0；阻塞/唤醒点=无；权限检查点=ns 归属 + mode/uid/gid；生命周期=ns 销毁时对象自动销毁

```dot
digraph G_L_L3_04 {
  rankdir=TB; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L3-04｜ipc_namespace 与 SysV/POSIX IPC 隔离｜范式：结构化";
  subgraph cluster_host { label="宿主 IPC namespace（权限检查点：ns 归属 + mode/uid/gid）"; style=dashed; color="#c33";
    subgraph cluster_ns1 { label="namespace A"; color="#36c";
      node [shape=record];
      a1 [label="{SysV msg/sem/shm|kern_ipc_perm id 空间}"];
      a2 [label="{POSIX MQ /dev/mqueue|斜杠名}"];
    }
    subgraph cluster_ns2 { label="namespace B（不可见 A 的对象）"; color="#36c";
      node [shape=record];
      b1 [label="{SysV msg/sem/shm|独立 id 空间}"];
      b2 [label="{POSIX MQ /dev/mqueue|独立实例}"];
    }
  }
  ck [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：ns 归属 + mode/uid/gid"];
  lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：ns 销毁时对象自动销毁；SysV 裸用则内核持久"];
  bp [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：无（隔离属可见性，不是排队）"];
  ck -> a1; ck -> b1; a1 -> lf; b1 -> lf; a2 -> bp; b2 -> bp;
}
```

#### G-L-L3-05｜io_uring SQ/CQ 共享环与 syscall 边界｜语法 `mermaid`｜范式 `结构化`

关键标注要素：

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Setup : io_uring_setup 建立共享环(0 次控制面拷贝)
  Setup --> SQEFilled : 应用写 SQE 并推进 SQ tail
  SQEFilled --> Submitted : io_uring_enter / SQPOLL 消费
  Submitted --> CQEWritten : 内核写 CQE 并推进 CQ tail
  CQEWritten --> SQEFilled : 应用收割后继续提交
  CQEWritten --> Teardown : close + munmap
  Teardown --> [*]
  note right of Setup
    图 G-L-L3-05｜io_uring SQ/CQ 共享环与 syscall 边界
    内核对象：io_ring_ctx / SQ-CQ 环页 / SQE-CQE 数组
    拷贝次数：0 次控制面拷贝；数据面按 opcode（zc send 仍可能回退拷贝）
    权限检查点：setup 时 seccomp/LSM 过滤
    生命周期：fd 关闭与环解除映射
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-L-L3-06｜seccomp/LSM/capabilities 检查点｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：策略钩子层次需 cluster/rank 表达；按 11.3 第 5 行切 Graphviz

关键标注要素：内核对象=seccomp filter / LSM hook / capability 位图；拷贝次数=0；阻塞/唤醒点=无；权限检查点=syscall 入口→DAC→capability→LSM→seccomp；生命周期=随进程/策略加载

```dot
digraph G_L_L3_06 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-L-L3-06｜seccomp/LSM/capabilities 检查点｜范式：结构化｜拷贝次数：0";
  subgraph cluster_path { label="syscall 入口 → 内核对象：seccomp filter / LSM hook / capability 位图"; color="#36c";
    node [shape=record];
    s0 [label="{syscall 入口|系统调用号/参数}"];
    s1 [label="{DAC|uid/gid + mode}"];
    s2 [label="{capability|能力位图}"];
    s3 [label="{LSM hook|SELinux/AppArmor/BPF LSM}"];
    s4 [label="{seccomp BPF|可整体禁用 io_uring 三 syscall}"];
    s5 [label="{放行/EPERM|无阻塞唤醒点}"];
  }
  s0 -> s1 -> s2 -> s3 -> s4 -> s5;
  ck [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：以上五层逐层判定"];
  lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：随进程/策略加载；io_uring 另有 sysctl 关闭面"];
  ck -> s0; s5 -> lf;
}
```

### 导航图

#### G-L-NAV-01｜Linux IPC 机制分层总览｜语法 `mermaid`｜范式 `结构化`

关键标注要素：导航：分层模型 5 要素标注位置

```mermaid
flowchart TB
  subgraph L0["L0 场景层（不出现内核术语）"]
    S1["特权助手"]; S2["大块数据"]; S3["事件通知"]; S4["跨主机"]
  end
  subgraph L1["L1 接口层"]
    I1["API 范式/命名/消息边界"]; I2["对象契约（官方明示 IDL 时）"]
  end
  subgraph L2["L2 系统抽象层"]
    A1["命名空间/权限域/能力"]; A2["守护进程与按需启动"]
  end
  subgraph L3["L3 内核实现层"]
    K1["内核对象/队列/环形缓冲"]; K2["拷贝/映射路径"]; K3["等待队列与调度"]
  end
  S1 --> I1; S2 --> I1; S3 --> I1; S4 --> I1
  I1 --> A1; I2 --> A1; A2 --> A1
  A1 --> K1 --> K2 --> K3
  NOTE["图 G-L-NAV-01｜Linux IPC 机制分层总览｜范式：结构化｜5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期"]
```

## 本档图预算表（逐行登记节选）

| 图编号 | 层/类别 | 机制族/内容 | 语法 | 切换理由 | 范式 | 关键标注要素 |
|---|---|---|---|---|---|---|
| G-L-L1-01 | L1 主流程图 | pipe / FIFO | mermaid | — | 结构化 | 内核对象=pipe_inode_info 与 pipe_buffer 环；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=缓冲空/满进入等待队列、SIGPIPE；权限检查点=open 时 mode/uid/gid；生命周期=最后 close 后回收 |
| G-L-L1-02 | L1 主流程图 | signal / signalfd | mermaid | — | 结构化 | 内核对象=待处理信号位图与 siginfo 队列；拷贝次数=仅控制信息，无业务数据拷贝；阻塞/唤醒点=信号递送打断或 signalfd 可读唤醒；权限检查点=kill 权限与 PID namespace；生命周期=随进程或 signalfd 关闭 |
| G-L-L1-03 | L1 主流程图 | System V IPC 三件套 | mermaid | — | 结构化 | 内核对象=kern_ipc_perm + msg/shm/sem 对象；拷贝次数=2 次（msgsnd/msgrcv 经内核）；阻塞/唤醒点=msgrcv/semop 阻塞与唤醒；权限检查点=msgget/shmget/semget 时 mode/uid/gid；生命周期=内核持久，需 IPC_RMID 或 ns 销毁 |
| G-L-L1-04 | L1 主流程图 | POSIX IPC 三件套 | mermaid | — | 结构化 | 内核对象=mqd_t / shm 文件对象 / sem_t；拷贝次数=2 次（消息经内核）；阻塞/唤醒点=mq_receive/mq_timedsend 阻塞与 mq_notify；权限检查点=mq_open/shm_open 的 mode 与挂载；生命周期=mq_unlink/shm_unlink 后回收；未 unlink 内核持久 |
| G-L-L1-05 | L1 主流程图 | AF_UNIX 本机套接字 | mermaid | — | 结构化 | 内核对象=socket / sock 与 skb 接收队列；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=recv 阻塞、epoll 就绪唤醒；权限检查点=路径权限位或 SO_PEERCRED；生命周期=最后 close 后回收 |
| G-L-L1-06 | L1 主流程图 | AF_INET / TCP / UDP | mermaid | — | 结构化 | 内核对象=socket 与协议栈队列；拷贝次数=2 次（用户↔内核）+ 网卡 DMA；阻塞/唤醒点=阻塞 recv / epoll / 超时重传；权限检查点=iptables/nftables、LSM 与端口权限；生命周期=close 后引用计数回收 |
| G-L-L1-07 | L1 主流程图 | SCM_RIGHTS / 对端凭据 | mermaid | — | 结构化 | 内核对象=cmsg 附属数据与打开文件描述引用；拷贝次数=0 次数据拷贝（传 fd 引用）；阻塞/唤醒点=recvmsg 等待附属数据到达；权限检查点=SO_PASSCRED / 内核生成 SO_PEERCRED；生命周期=新 fd 安装后独立引用计数 |
| G-L-L1-08 | L1 主流程图 | eventfd / timerfd | mermaid | — | 结构化 | 内核对象=eventfd 8 字节计数器 / timerfd 定时器对象；拷贝次数=8 字节控制信息；阻塞/唤醒点=epoll 可读唤醒 / read 阻塞；权限检查点=fd 传递时即完成能力转移；生命周期=close 后回收 |
| G-L-L1-09 | L1 主流程图 | memfd | mermaid | — | 结构化 | 内核对象=匿名 inode + shmem 页 + seals；拷贝次数=0 次数据拷贝；阻塞/唤醒点=无内置阻塞，另配 futex/eventfd；权限检查点=sealing 与 fd 传递时的能力；生命周期=fd 引用计数与文件页回收 |
| G-L-L1-10 | L1 主流程图 | pidfd | mermaid | — | 结构化 | 内核对象=struct pid 与匿名 inode；拷贝次数=仅控制信息；阻塞/唤醒点=poll/waitid 阻塞至进程退出；权限检查点=pidfd 能力 + ptrace 访问模式；生命周期=fd 关闭后释放 pid 引用 |
| G-L-L1-11 | L1 主流程图 | io_uring | mermaid | — | 结构化 | 内核对象=SQ/CQ 共享环、SQE/CQE 数组；拷贝次数=0 次控制面拷贝；数据面按 opcode；阻塞/唤醒点=io_uring_enter 等待或 SQPOLL 唤醒；权限检查点=setup 时权限与 seccomp 过滤；生命周期=fd 关闭、环解除映射后回收 |
| G-L-L1-12 | L1 主流程图 | D-Bus | mermaid | — | 结构化 | 内核对象=总线守护进程与 AF_UNIX 传输；拷贝次数=2 次（客户端→总线→服务端）；阻塞/唤醒点=方法调用等待回复、信号投递唤醒；权限检查点=策略文件、polkit 与 SASL/EXTERNAL 认证；生命周期=总线名释放与连接断开 |
| G-L-L1-13 | L1 主流程图 | Binder | mermaid | — | 结构化 | 内核对象=binder_node / binder_ref / 事务栈；拷贝次数=1 次（一次拷贝 + 映射）；阻塞/唤醒点=binder_thread_read 阻塞唤醒；权限检查点=驱动层 selinux 与句柄权限；生命周期=引用计数与节点回收 |
| G-L-L2-01 | L2 消息队列图 | System V 消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=kern_ipc_perm + msg_queue；拷贝次数=2 次（msgsnd/msgrcv）；阻塞/唤醒点=msgrcv 阻塞与 msgsnd 唤醒；权限检查点=IPC namespace + mode/uid/gid；生命周期=内核持久，IPC_RMID 或 ns 销毁 |
| G-L-L2-02 | L2 消息队列图 | POSIX 消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=mqueue_inode_info + /dev/mqueue；拷贝次数=2 次（mq_send/mq_receive）；阻塞/唤醒点=mq_receive 阻塞与 mq_notify 唤醒；权限检查点=斜杠名 + IPC namespace + mode；生命周期=mq_unlink 后回收；未删则内核持久 |
| G-L-L2-03 | L2 消息队列图 | io_uring SQ/CQ 双环 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=io_ring_ctx + 共享环页；拷贝次数=0 次控制面拷贝；数据面按 opcode；阻塞/唤醒点=io_uring_enter 等待与 SQPOLL 唤醒；权限检查点=setup fd + seccomp/LSM 策略域；生命周期=fd 关闭、环解除映射回收 |
| G-L-L2-04 | L2 消息队列图 | D-Bus 总线消息转发队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=总线守护进程连接对象；拷贝次数=2 次（客户端→总线→服务端）；阻塞/唤醒点=方法调用等待回复、信号投递唤醒；权限检查点=总线策略 + polkit + 认证上下文；生命周期=总线名释放与连接断开 |
| G-L-L2-05 | L2 消息队列图 | eventfd / signalfd 事件计数队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=eventfd 计数器 / signalfd 信号队列；拷贝次数=8 字节控制信息；阻塞/唤醒点=epoll 就绪唤醒 / read 阻塞；权限检查点=fd 能力 + epoll 兴趣列表；生命周期=fd close 后回收 |
| G-L-L2-06 | L2 消息队列图 | Binder 事务 todo 队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=binder_proc / binder_thread / binder_node；拷贝次数=1 次拷贝 + 目标进程映射；阻塞/唤醒点=binder_thread_read 阻塞唤醒；权限检查点=Service Manager 句柄 + selinux 策略；生命周期=引用计数与节点回收 |
| G-L-L3-01 | L3 内核层 | fd 三层对象模型 | mermaid | — | 结构化 |  |
| G-L-L3-02 | L3 内核层 | pipe_buffer 环形队列 | dot | 环形缓冲槽位与生产消费序号需 record/rank 原生表达；按 11.3 第 1 行切 Graphviz | 结构化 | 内核对象=pipe_inode_info + pipe_buffer 环；拷贝次数=2 次（splice/vmsplice 可降为页引用）；阻塞/唤醒点=空/满等待队列；权限检查点=open 时；生命周期=最后 close |
| G-L-L3-03 | L3 内核层 | epoll 就绪队列与等待链 | mermaid | — | 结构化 |  |
| G-L-L3-04 | L3 内核层 | ipc_namespace 与 SysV/POSIX IPC 隔离 | dot | 命名空间包含关系与对象隔离需 cluster/compound；按 11.3 第 5 行切 Graphviz | 结构化 | 内核对象=ipc_namespace + kern_ipc_perm 数组 + mqueue fs；拷贝次数=0；阻塞/唤醒点=无；权限检查点=ns 归属 + mode/uid/gid；生命周期=ns 销毁时对象自动销毁 |
| G-L-L3-05 | L3 内核层 | io_uring SQ/CQ 共享环与 syscall 边界 | mermaid | — | 结构化 |  |
| G-L-L3-06 | L3 内核层 | seccomp/LSM/capabilities 检查点 | dot | 策略钩子层次需 cluster/rank 表达；按 11.3 第 5 行切 Graphviz | 结构化 | 内核对象=seccomp filter / LSM hook / capability 位图；拷贝次数=0；阻塞/唤醒点=无；权限检查点=syscall 入口→DAC→capability→LSM→seccomp；生命周期=随进程/策略加载 |
| G-L-NAV-01 | 导航图 | Linux IPC 机制分层总览 | mermaid | — | 结构化 | 导航：分层模型 5 要素标注位置 |

---

## 本档大纲偏差核验摘要

> 完整登记见《三大系统IPC原理对比专题报告.md》§0；本档相关条目已就地修正。

| 编号 | 位置 | 修正要点 |
|---|---|---|
| 5 | 0.5/8.3 | 删去无官方依据的「6.5 pidfd 增强」，改为 5.1/5.3/5.6/5.10/6.9 精确锚点 |
| 6 | 9-⑥ | 改为「经典 API 未整体移除，但存在 IPC namespace 隔离、io_uring 默认禁用与系统级关闭」 |
| 13 | 12.2.3 | 内核文档入口补 `doc/html/latest` 与具体页面，记 man-pages 6.20 版本与访问日期 2026-12-25 |
| 18 | 10.1 | 发行版矩阵按「内核版本+config / libc+init / D-Bus 实现 / ns+seccomp+LSM / 容器裁剪」逐格三层归因 |
| 19 | 13.3.1 | io_uring、memfd、pidfd、SCM_RIGHTS、SysV IPC、MQ、LSM、seccomp、Binder、D-Bus 条目简介修正 |


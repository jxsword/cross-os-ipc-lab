---
文档性质：中英文术语对照表（独立工具档，不计入「4 份报告」）
时间基准：2026-12-22（Asia/Shanghai）
唯一术语锚点：四份报告正文首次出现术语须与本表一致；新增术语须回填本表并保持排序
---

# IPC 专用术语中英文对照表

> 列：英文全称 | 简写 | 中文 | 简介；按英文全称不区分大小写的字典序升序排列；「—」表示无通用简写；共 138 条。
> 本表条数、4 列与排序经正式调研逐行复算通过（首 Access Control List，末 Zero-Copy）；27 条简介/中文按官方原文核验修正，条数与排序不变。

| 英文全称 | 简写 | 中文 | 简介 |
|---|---|---|---|
| Access Control List | ACL | 访问控制列表 | 挂载在内核对象/文件上的权限条目集合，决定哪些主体可打开或访问该 IPC 端点。 |
| Activation | — | 服务激活 | 总线或服务管理器按名字按需启动服务进程的机制，D-Bus、launchd、COM 均涉及。 |
| Advanced Local Procedure Call | ALPC | 高级本地过程调用 | Windows NT 内核提供的高速本地消息传递端口机制，是本地 RPC 的传输骨干；属内核内部机制，非公开稳定编程面，稳定面为 RPC Runtime。 |
| Anonymous Pipe | — | 匿名管道 | 无文件系统名字、依赖进程继承文件描述符的单向字节流通道，仅用于有亲缘关系进程。 |
| App Sandbox | — | 应用沙箱 | macOS 以 SBPL 规则限制进程可访问资源的隔离机制，通过 mach-lookup 等规则约束 IPC 端点可见性；基于 MACF 策略钩子。 |
| App Service | — | 应用服务 | UWP/打包应用间通过 ValueSet 交换基本类型属性包的受约束通信方式。 |
| AppContainer | — | 应用容器 | Windows 8 起引入的轻量级限制性进程执行环境，带独立对象命名空间与能力 SID；官方口径为 AppContainer 隔离，打包应用/包标识不等同于处在 AppContainer 中。 |
| Apple Events | AE | Apple 事件 | macOS 高层应用间事件消息机制，用于脚本化与跨应用控制，属遗留框架层。 |
| Asynchronous I/O | AIO | 异步 I/O | 提交请求后不阻塞调用者、由完成通知或完成队列回收结果的 I/O 范式。 |
| Audit Session Identifier | ASID | 审计会话标识符 | 标识登录/审计会话的编号，XPC 与 D-Bus 可用于对端身份关联。 |
| Audit Token | — | 审计令牌 | 内核签发的不可伪造对端身份凭证（audit_token_t，含 pid/uid/gid/asid 等），用于替代易被复用的 PID 做客户端校验。 |
| Backpressure | — | 背压 | 缓冲区或队列满时反向抑制生产者的流控现象，是消息队列与字节流的核心语义差异之一。 |
| Binder | — | Binder | Android 基于驱动的事务式 IPC，以对象引用、句柄与 fd 传递为主，不直接搬运大对象；主线内核有 binderfs/驱动，但接口与策略偏 Android，非桌面通用稳定 ABI。 |
| Blocking Read/Write | — | 阻塞读写 | 缓冲区空/满时读写方进入等待队列、由对端操作唤醒的同步语义。 |
| Bootstrap Namespace | — | 引导命名空间 | launchd 管理的分层服务名注册空间（全局/每用户/每会话），本质是字符串服务名→send right 映射；不是 DNS 式全局命名。 |
| Bootstrap Port | — | 引导端口 | 进程持有的、用于向 launchd 查询与注册具名服务的 Mach 端口发送权利。 |
| Bus Name | — | 总线名 | D-Bus 中标识连接的名字，分唯一连接名与可被拥有的熟知总线名。 |
| Byte Stream | — | 字节流 | 无消息边界的连续数据传输形态，管道与 SOCK_STREAM 套接字采用此形态。 |
| Capability | — | 能力 | 不可伪造的访问凭证，持有即获得对某对象的特定操作权（如 Mach port right）。 |
| CFMessagePort | — | Core Foundation 消息端口 | Core Foundation 提供的轻量本地消息端口封装，构建在 Mach 消息之上。 |
| Cgroup | — | 控制组 | Linux 对进程组做资源限额与归属追踪的内核机制，与 IPC 隔离常配合出现。 |
| Clipboard | — | 剪贴板 | Windows 以标准/自定义格式做松散耦合数据中转的全局共享存储区。 |
| Cluster Subgraph | — | 簇子图 | Graphviz 中以 cluster 前缀命名的子图，被布局为带包围框的严格层次容器。 |
| Code Signing Requirement | — | 代码签名要求 | 以签名标识、团队标识、entitlement 等条件约束 XPC 对端进程的声明式校验规则（表达式化、由内核/框架求值，非简单白名单）；C 侧 API 自 12.0、NSXPCConnection 侧自 13.0、轻量要求自 14.4、requirement 对象自 26.0。 |
| Completion Queue | CQ | 完成队列 | io_uring 中内核回写操作结果的共享环形队列。 |
| Completion Queue Event | CQE | 完成队列事件 | 完成队列中的单条结果记录，携带领先操作标识与返回值。 |
| Component Object Model | COM | 组件对象模型 | Windows 的二进制接口与对象契约标准，进程外 COM 服务器构成跨进程调用。 |
| Copy-on-Write | COW | 写时复制 | 大块数据传递时先共享页、仅在写入时复制的优化，Mach 消息可采用。 |
| D-Bus | — | D-Bus 消息总线 | freedesktop 定义的低开销消息总线协议，含系统总线、会话总线、方法与信号、激活与安全策略；属用户态总线协议，内核只提供 AF_UNIX 等传输端点。 |
| Datagram | — | 数据报 | 保留消息边界、不保证送达确认的传输单元，邮件槽广播与 SOCK_DGRAM 采用。 |
| Discretionary Access Control List | DACL | 自主访问控制列表 | 安全描述符中逐项允许/拒绝主体访问的列表，Windows 对象权限检查的核心。 |
| Distributed Component Object Model | DCOM | 分布式组件对象模型 | COM 的跨机器扩展，使进程外组件调用可跨主机进行。 |
| Distributed Notifications | — | 分布式通知 | NSDistributedNotificationCenter 提供的跨进程广播通知，不携带复杂数据。 |
| Distributed Objects | DO | 分布式对象 | NeXT/Cocoa 时代以 NSConnection、NSDistantObject 做远程消息发送的对象化 IPC，已被官方标记 Deprecated/Legacy，官方推荐路径为 XPC。 |
| Dynamic Data Exchange | DDE | 动态数据交换 | Windows 早期基于消息的共享数据协议，网络 DDE 于 Vista 起不再实现。 |
| Entitlement | — | 授权项 | 嵌入代码签名的键值对，声明进程可使用的受保护能力，macOS 沙箱与 XPC 校验依据。 |
| epoll | — | 事件轮询 | Linux 就绪态事件多路复用接口，使 fd 化 IPC 原语可统一进入事件循环。 |
| eventfd | — | 事件文件描述符 | 以 8 字节计数器传递事件通知的 fd 化原语，可被 epoll 监听并跨进程传递。 |
| Exported Object | — | 导出对象 | NSXPCConnection 等框架中由服务端暴露、供对端通过代理调用的对象。 |
| File Descriptor | FD | 文件描述符 | 进程级整数索引，指向内核打开文件描述，是 Linux 一切皆 fd 命名与传递的基础。 |
| File Mapping | — | 文件映射 | Windows 将文件/页文件区域映射到进程地址空间以实现共享内存的机制，内核对象为 Section（节对象），创建时施加 DACL 与完整性级别检查。 |
| First In First Out | FIFO | 先进先出特殊文件 | 在文件系统中有名字的命名管道，使无亲缘关系进程可打开同一通道。 |
| Flowchart | — | 流程图 | 以节点与有向边描述步骤、分支与数据流向的图型，是本调研 L1 主图形式。 |
| Full Duplex | — | 全双工 | 同一通道可同时双向传输，socketpair 与命名管道双工模式具备该性质。 |
| Grand Central Dispatch | GCD | 大中央调度 | Apple 的队列与任务调度框架，XPC 连接把消息处理关联到 dispatch queue。 |
| Graphviz | DOT | Graphviz 图形工具集 | 以 DOT 语言描述图、由 dot/neato 等布局引擎渲染的工具集，擅长层次与簇结构。 |
| Half Duplex | — | 半双工 | 同一通道仅支持单向传输，双向需建立两条通道。 |
| Handle | — | 句柄 | Windows 进程句柄表中的对象引用，经对象管理器做权限检查与生命周期管理。 |
| Hardened Runtime | — | 强化运行时 | macOS 通过代码签名与库校验限制运行时代码注入的保护机制。 |
| Hybrid Kernel | — | 混合内核 | 保留微内核层次思想但把多数系统服务放回内核地址空间的架构，XNU 与 NT 属此类。 |
| I/O Completion Port | IOCP | I/O 完成端口 | Windows 把重叠 I/O 完成事件汇聚到队列并管理工作线程并发的机制。 |
| Integrity Level | IL | 完整性级别 | Windows 基于令牌的强制完整性标签，与 AppContainer 属性正交，影响对象可写性。 |
| Interface Definition Language | IDL | 接口定义语言 | 声明跨进程接口、方法与参数类型的中性描述语言，MSRPC/COM/D-Bus/Binder 均以不同形式使用。 |
| Interprocess Communication | IPC | 进程间通信 | 独立地址空间进程之间经由内核中介交换数据或事件的所有机制统称。 |
| io_uring | — | io_uring 异步环形接口 | Linux 5.1 起以提交环/完成环共享内存减少系统调用陷入的异步接口；控制面 0 次拷贝，数据路径按 opcode 且仍受权限与 seccomp 约束，并非完全零拷贝。 |
| IPC Namespace | — | IPC 命名空间 | Linux 隔离 System V/POSIX IPC 对象可见性的命名空间，容器场景下形成受限边界。 |
| Kernel Object | — | 内核对象 | 由内核分配、引用计数、受权限检查保护的数据结构，IPC 端点的实体形态。 |
| kqueue | — | 内核事件队列 | BSD/macOS 的事件通知与就绪监听接口，Linux epoll 的架构对应物。 |
| Launch Agent | — | 启动代理 | launchd 中每登录用户一份、以该用户身份运行的用户态作业。 |
| Launch Daemon | — | 启动守护进程 | launchd 中系统范围、常以 root 运行并可注册 MachServices 具名端点的作业。 |
| launchd | — | launchd | macOS 的初始化与服务管理守护进程，负责服务注册、按需启动、空闲回收与崩溃重启。 |
| Linux Security Modules | LSM | Linux 安全模块 | Linux 内核可插拔强制访问控制钩子框架；SELinux/AppArmor/BPF LSM 等基于它实施 MAC，叠加 DAC 与 capability，不是单一模块的总开关。 |
| Local Procedure Call | LPC | 本地过程调用 | NT 早期本地通信机制，后演进为 ALPC。 |
| Local Remote Procedure Call | LRPC | 本地 RPC | MSRPC 在本机选择的传输路径（协议序列 ncalrpc），通常落到 ALPC 端口；属优化本地过程调用，不是独立于 LPC/ALPC 的第三套 IPC 机制。 |
| Mach Interface Generator | MIG | Mach 接口生成器 | 把过程式接口定义编译成基于 Mach 消息的桩代码的工具。 |
| Mach Message | — | Mach 消息 | Mach IPC 的传输单元，可含内联数据、线外内存描述符、端口权利与内核隐式属性。 |
| Mach Port | — | Mach 端口 | 受内核保护的单工通信通道兼能力句柄，本质为消息队列，凭 port right 访问。 |
| Mach Port Right | — | Mach 端口权利 | 对端口的发送/接收/一次发送等能力凭证，接收权利同一时刻仅一个任务持有，发送权利可被多个任务持有与传递；是可传递能力，不是权限位或 ACL。 |
| Mailslot | — | 邮件槽 | Windows 基于数据报的单向短消息机制，支持向域内同名槽广播，无送达确认；远程邮件槽基于 SMB1/NetBIOS 数据报，Windows 11 Insider Build 25314 起默认禁用，Windows Server 2025 官方措辞为「已弃用」而非「不再支持/已移除」。 |
| Mandatory Access Control Framework | MACF | 强制访问控制框架 | XNU 内核的策略钩子框架，沙箱（Seatbelt）、SIP 等策略通过它拦截 mach-lookup 等操作；与 MAC 地址过滤无关。 |
| Marshaling | — | 封送/编组 | 把结构化参数按线格式序列化为消息字节、并在对端解封的过程。 |
| memfd | — | 匿名内存文件描述符 | RAM-backed 匿名内存文件对象，可 mmap、施加 seals（密封）、经 fork/exec 继承或 SCM_RIGHTS 传递并映射共享；不等同于 tmpfs 文件，也不等同于匿名 mmap 单项。 |
| Memory-Mapped File | mmap | 内存映射文件 | 把同一物理页/文件区域映射进多进程地址空间，实现零拷贝共享数据面。 |
| Mermaid | — | Mermaid 图表语法 | 以文本声明图型的图表语言，本调研的默认基线图语法。 |
| Message Boundary | — | 消息边界 | 接收方能识别单次发送单元的语义，消息队列/数据报具备、字节流不具备。 |
| Message Bus | — | 消息总线 | 接受多进程连接并在其间转发消息、提供命名与激活的中间件形态。 |
| Message Queue | MQ | 消息队列 | 内核维护的带边界消息链表，支持按类型或优先级取消息，并具背压与持久性；System V 按类型选择消息，POSIX 按优先级出队且 Linux 上 mqd_t 可入 epoll。 |
| Microsoft Remote Procedure Call | MSRPC | 微软远程过程调用 | Windows 遵循 OSF DCE 的 RPC 实现，本机走 LRPC/ALPC，跨机走网络传输。 |
| Monolithic Kernel | — | 宏内核 | 文件系统、网络栈、驱动等多数系统服务同处内核地址空间的架构，Linux 属此类。 |
| Named Pipe | — | 命名管道 | Windows 具名、可多实例、支持本机或跨机的单向/双工管道，受安全检查约束。 |
| Namespace | — | 命名空间 | 名字与对象可见性的作用域，三系统分别以 fd/对象管理器目录/port right 命名空间体现。 |
| Network DDE | NetDDE | 网络 DDE | DDE 的网络扩展，官方自 Vista 起 Nddeapi.dll 所有调用返回 NDDE_NOT_IMPLEMENTED。 |
| NSConnection | — | NSConnection | Foundation 分布式对象体系中管理跨线程/跨进程通信连接的对象，已弃用。 |
| NSDistributedNotificationCenter | — | 分布式通知中心 | Cocoa 提供的跨进程广播通知中心，适合低频异步信号。 |
| NSPort / NSMachPort | — | 端口对象 | Foundation 对 Mach 端口/消息端口的面向对象封装，用于分布式对象与原始消息。 |
| NSXPCConnection | — | NSXPCConnection | Foundation 高层 XPC API，以协议与远程对象代理实现双向透明方法派发；macOS 10.8+，setCodeSigningRequirement 自 13.0 起可用。 |
| Object Manager | — | 对象管理器 | NT Executive 中统一命名、句柄、引用计数与安全检查的内核子系统。 |
| Object Path | — | 对象路径 | D-Bus 中形如 /org/freedesktop/Name 的层次化对象标识。 |
| Object-Oriented Programming | OOP | 面向对象编程 | 以类、接口、协议、代理与继承组织描述的范式，仅用于官方明示对象模型的框架层。 |
| Out-of-Line Data | OOL | 线外数据 | Mach 消息中以内存描述符引用、走 vm_map_copy/COW 避免内联双拷贝的大块数据传递方式；与「越界代码」无关。 |
| Pasteboard | — | 粘贴板 | macOS 对应剪贴板的跨应用数据中转机制。 |
| PID File Descriptor | pidfd | 进程文件描述符 | Linux 以 fd 稳定引用进程、避免 PID 复用并可经 SCM_RIGHTS 传递的机制；版本锚点 5.1 pidfd_send_signal、5.3 pidfd_open、5.6 pidfd_getfd、5.10 PIDFD_NONBLOCK、6.9 PIDFD_THREAD（大纲所称 6.5 增强无官方 S/A 依据）。 |
| Pipe | — | 管道 | 内核环形缓冲实现的单向字节流通道，生命周期随进程。 |
| PlantUML | — | PlantUML 图表语言 | 以文本生成 UML 与非 UML 图的语言，本调研承载类图、对象图、JSON 与时序增强。 |
| polkit | — | polkit 授权框架 | Linux 桌面/系统用于判定 D-Bus 调用是否获授权的策略组件。 |
| POSIX IPC | — | POSIX IPC | 以斜杠字符串命名、返回描述符、可 unlink 回收的消息队列/共享内存/信号量接口族。 |
| Priority Queue | — | 优先级队列 | 按消息优先级而非严格 FIFO 出队的队列，POSIX mq 与部分总线策略的核心语义。 |
| Privilege Separation | — | 特权分离 | 把应用按所需资源权限拆成多个进程，缩小单点被攻破后的影响面。 |
| Process Isolation | — | 进程隔离 | 各进程拥有独立虚拟地址空间与句柄/fd 表，是 IPC 存在的前提。 |
| Proxy / Stub | — | 代理与桩 | 客户端侧代理把本地调用封送为消息，服务端侧桩解封并分发的成对构件。 |
| Quadrant Chart | — | 象限图 | 以两轴划分四象限摆放条目的图型，用于性能×维护成本等策略矩阵。 |
| Receive Right | — | 接收权利 | 允许从端口消息队列读取消息的 Mach 能力，同一端口仅一个任务可持有。 |
| Remote Mailslot Protocol | MS-MAIL | 远程邮件槽协议 | 基于 SMB1/NetBIOS 数据报的广播协议，Windows 11 Insider 25314 起默认禁用（错误 3025）；Server 2025 官方措辞为「已弃用」，预告未来可能移除并给出公开警告。 |
| Remote Procedure Call | RPC | 远程过程调用 | 把跨保护域或跨主机调用包装为本地函数调用语义的范式，依赖 IDL 与封送。 |
| Ring Buffer | — | 环形缓冲区 | 以读写指针循环复用的固定容量缓冲结构，管道、io_uring、共享内存队列普遍采用。 |
| SCM_RIGHTS | — | 套接字控制消息-描述符传递 | AF_UNIX sendmsg 附属数据中传递打开文件描述引用的机制，内核在接收方安装新 fd 号；等同能力委托，不复制被传文件的数据。 |
| seccomp | — | 安全计算模式 | Linux 按系统调用号/参数以 BPF 过滤进程可用系统调用的沙箱机制，可整体禁用 io_uring；无法替代 namespace、capability 与 LSM。 |
| Security Descriptor | SD | 安全描述符 | Windows 对象上承载所有者、DACL、SACL 的结构，决定谁能打开该端点。 |
| Semaphore | — | 信号量 | 以计数与等待队列实现 PV 原子操作的同步原语，不传递业务数据。 |
| Send Right | — | 发送权利 | 允许向端口消息队列写入消息的 Mach 能力，可被多个任务持有与传递。 |
| Sequence Diagram | — | 时序图 | 按时间顺序展示参与者之间消息往返的图型，用于连接建立与请求响应。 |
| Service Manager | — | 服务管理器 | Binder 中登记与查询服务句柄的注册表角色。 |
| Shared Memory | SHM | 共享内存 | 多进程映射同一物理页实现零拷贝数据面，必须额外配同步原语。 |
| Signal | — | 信号 | 以信号编号做异步事件通知、承载信息极少的传统 UNIX 机制。 |
| signalfd | — | 信号文件描述符 | 把待处理信号转为可读 fd 的 Linux 原语，使信号进入 epoll 事件面。 |
| Socket Control Message | — | 套接字控制消息 | sendmsg/recvmsg 的附属数据通道，承载凭据、fd、pidfd 等带外信息。 |
| Socketpair | — | 套接字对 | 一次创建两个已连接 AF_UNIX 端点的全双工通道，常用于父子进程。 |
| State Diagram | — | 状态图 | 描述对象状态与事件迁移的图型，用于连接生命周期与故障模式。 |
| Structured Description | — | 结构化描述 | 以固定字段、表、状态机与数据流组织原理文字的范式，本调研的主线描述方式。 |
| Submission Queue | SQ | 提交队列 | io_uring 中应用写入请求、内核消费的共享环形队列。 |
| Submission Queue Entry | SQE | 提交队列项 | 提交队列中的单条操作请求，含操作码与参数。 |
| System Call | syscall | 系统调用 | 用户态进入内核请求服务的受控入口，是 IPC 拷贝与权限检查的发生点。 |
| System V IPC | SysV IPC | System V IPC | 以 key_t/ftok（或 IPC_PRIVATE）整数标识、内核持久、需显式 IPC_RMID 回收的 msg/sem/shm 三类内核对象；sem 不传业务数据，全部受 IPC namespace 隔离。 |
| systemd | — | systemd | Linux 主流 init 与服务管理器，提供 sd-bus、socket 激活、pidfd 化进程追踪等。 |
| Thread Migration | — | 线程迁移 | Mach 3.0 让服务端借用客户端资源执行 RPC 事务以减少调度与缓冲开销的原语；macOS 未开放给第三方，且与「线程调度迁移」不是同一概念。 |
| Timeline | — | 时间线图 | 按时间顺序排列事件的图型，用于版本演进与舍弃时间线。 |
| timerfd | — | 定时器文件描述符 | 把定时器到期事件转为可读 fd 的 Linux 原语，可统一进 epoll。 |
| Unix Domain Socket | UDS | Unix 域套接字 | 本机 AF_UNIX 套接字，支持流/数据报/顺序包、描述符传递与对端凭据。 |
| ValueSet | — | 值集 | Windows 应用服务中承载基本类型属性包的数据容器。 |
| Virtual Address Space | — | 虚拟地址空间 | 进程可见的独立地址范围，共享内存即通过映射同一物理页突破其隔离。 |
| Well-known Bus Name | — | 熟知总线名 | D-Bus 中可被服务按需拥有、供客户端按名字寻址的稳定名称。 |
| Window Message | — | 窗口消息 | Windows GUI 以消息队列向窗口过程投递的消息，可做松散耦合的进程间通知。 |
| Windows Sockets | Winsock | Windows 套接字 | Windows 上 BSD 风格套接字 API 实现，承载 TCP/UDP 及本机回环通信。 |
| Windows Subsystem for Linux | WSL | 适用于 Linux 的 Windows 子系统 | Windows 上运行 Linux 用户态/内核的环境，其 IPC 可用性取决于 WSL1 与 WSL2 的分层差异。 |
| XNU | — | XNU 混合内核 | macOS 内核，Mach 3.0 与 BSD、IOKit 同处内核地址空间，形成 port/fd 双栈。 |
| XPC | — | XPC 跨进程通信框架 | Apple 基于 Mach 消息封装、与 launchd/GCD/沙箱集成的结构化消息 IPC 框架。 |
| XPC Service | — | XPC 服务 | 打包在 App 内、由 launchd 按需启动、与客户端生命周期绑定的每客户端独立进程。 |
| Zero-Copy | — | 零拷贝 | 减少/避免用户态与内核态之间重复复制的统称，靠共享映射或线外描述符达成；本调研统一按「用户↔内核」拷贝次数计口径，共享映射仍有缺页与页表成本。 |

## 核验修正说明

以下 27 条在正式调研核验后修正了中文/简介（英文全称与排序位置不变），修正依据见《三大系统IPC原理对比专题报告.md》§0 偏差登记 A-19 与各系统档引用来源：

- **Advanced Local Procedure Call**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **App Sandbox**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **AppContainer**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Audit Token**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Binder**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Bootstrap Namespace**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Code Signing Requirement**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **D-Bus**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Distributed Objects**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **File Mapping**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **io_uring**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Linux Security Modules**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Local Remote Procedure Call**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Mach Port Right**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Mailslot**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Mandatory Access Control Framework**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **memfd**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Message Queue**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **NSXPCConnection**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Out-of-Line Data**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **PID File Descriptor**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Remote Mailslot Protocol**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **SCM_RIGHTS**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **seccomp**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **System V IPC**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Thread Migration**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。
- **Zero-Copy**：按官方原文/手册对齐译名或补齐版本锚点、能力语义与口径限定。

> 规则提醒：OOP 术语仅用于官方明示对象模型/IDL 的框架层；内核对象一律用「内核对象 / 数据结构 / 权利 / 句柄 / 描述符」表述，不拟人化为「类实例」，不构造继承体系。

---
文档性质：正式调研报告分档（按《三大系统IPC机制调研计划.md》第 14 章拆分）
时间基准：2026-12-22（Asia/Shanghai）
数据截至：2026-12-22
对应骨架章节：4.x / 8.2 / 8.5 macOS 部分 / 9 乙型第 4、5 条 / 11 图预算 macOS 档
口径摘要版本：v1.0（正式调研核验后修订）
术语表指针：`IPC术语中英文对照表.md`（138 条，唯一术语锚点）
规范定义位置：`三大系统IPC原理对比专题报告.md`（L0~L3、12+6 维、打分口径、范式决策、图形语法、证据分级、官方 URL 全表）
---

# macOS 进程间通信（IPC）机制调研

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

> 时间基准：2026-12-22（Asia/Shanghai）。本报告为《三大系统IPC机制调研计划》大纲的正式调研正文，只讲原理、不写代码。证据分级：S=Apple 官方/归档文档、A=XNU 源码与安全更新说明、B=Apple Developer Forums / WWDC、C=学术旁证。标注「合理推断（需验证）」处均未经官方原文确认。修订记录：2026-12-26 按 macos 分支 S1 CI 实测（macos-26 / Apple clang 21，run 51856078188）修订 §3 问题清单 13 处，修订处在行内标注「CI 实证」。核心结论先行：
> 1. macOS IPC 的「全部方式」可收敛为一棵以 Mach port 为唯一内核原语的树：所有高层机制（XPC / NSXPC / CFMessagePort / DO / Apple Events / Pasteboard）最终都落到 mach_msg，BSD-POSIX IPC 是与之并列的第二栈而非替代栈。
> 2. port right 是能力（capability），接收权利唯一、发送权利可复制，这是 Mach 的「根本安全机制」；launchd 的引导命名空间把能力名（service name）映射到 port right，并承担按需启动与崩溃重启。
> 3. XPC C API 于 10.7 引入、NSXPCConnection 于 10.8 引入（官方 Availability 明示）；客户端身份校验从 PID 迁移到代码签名要求/audit token 的官方 API 是分版本逐步给出的，大纲 13.x 的概括在「Ventura 13 起鼓励」这一点上**不准确**（13.0 才有 NSXPCConnection 侧 API，C API 早在 12.0 就有）。
> 4. 大纲 0.2 的「27.2.1」已过期：2026-12-22 时点官方支持页列出 macOS 27 Golden Gate 最新为 **27.3.1**，Tahoe 26 为 26.7.5，Sequoia 15 为 15.8.5，Sonoma 14 为 14.8.10。
> 5. 大纲 12.2.2 中 `HT201260` 仍可访问并已重定向到新版「确定你的 Mac 使用的是哪个 macOS 版本」页面（现行 ID 109033），内容一致；`developer-rno.apple.com` 为镜像域名，建议改官方 `developer.apple.com`。

---

## 摘要：一棵 Mach 原语树撑起全部上层语义

macOS 的 IPC 不是若干并列的机制清单，而是一棵以 **Mach port + port right + mach_msg** 为根、以 `launchd` 引导命名空间为「名字→能力」解析层、以 XPC/NSXPC/DO/CFMessagePort/Apple Events/Pasteboard 为语义层的树；BSD-POSIX（pipe/FIFO/AF_UNIX/共享内存/kqueue）是与 Mach 同址共存的第二栈，二者通过 fd 与 port 的双向转换在同一进程内并存。XNU 作为 Mach 3.0 + BSD + IOKit 的同址混合内核，是「port/fd 双栈」的成因：Mach 侧以 port 为资源间接层，BSD 侧以 fd 为资源间接层，内核用 `fileproc` 把两者统一到同一进程描述符表，但语义与安全模型完全不同。

port right 的能力语义（接收权利唯一、发送权利可复制、可经 IPC 传递）是 Mach 的「根本安全机制」；`launchd` 把字符串服务名绑定到 port right，并提供按需启动、空闲回收、崩溃重启三件套。XPC 是这套原语的官方推荐封装：C API 于 10.7 引入，`NSXPCConnection` 于 10.8 引入，二者在「责任进程身份校验」上经历了 PID → audit token → 代码签名要求（C: 12.0，ObjC: 13.0）→ 轻量代码要求（14.4）→ requirement 对象（26.0）的五级演进。大纲中「Ventura 13 起鼓励改用代码签名要求」的说法只覆盖了 NSXPC 一侧，且把 C API 的 12.0 起点误并到 13，需要修正。Distributed Objects / `NSConnection` / `NSMachBootstrapServer` 已被官方标为 Legacy/Deprecated，推荐路径是 XPC；基于 PID 的客户端校验存在 PID 复用竞争，是大量提权漏洞的根因。

---

## 1. 研究口径、证据分级与穷举清单

**本报告的穷举口径**：凡能在 macOS 用户态跨进程传递字节或能力、且由内核或系统守护参与命名的机制，均计入；同一机制的不同语言绑定（C / ObjC / Swift）视为同一机制的不同「形」。下表给出全部机制与分层归属。L3=内核 Mach/BSD 原语层，L2=服务引导与命名层，L1=框架封装层，L0=应用语义层。

| 机制 | 分层 | 内核对象 | 官方状态（截至 2026-12-22） | 推荐度 |
|---|---|---|---|---|
| mach port / port right（send/receive/send-once/dead-name/port-set） | L3 | `ipc_port` / `ipc_space` | 现行（Mach 3.0 原语） | 仅系统层直接用 |
| mach_msg（含 OOL 描述符、大消息） | L3 | 消息队列 | 现行 | 仅系统层直接用 |
| MIG（Mach Interface Generator） | L3/L2 | 自动生成 RPC 桩 | 现行（私有/半公开） | 系统组件 |
| bootstrap port / launchd 引导命名空间 | L2 | launchd 持有的 name→right 映射 | 现行 | 服务注册标准 |
| XPC C API（libxpc，connection/listener/session/dictionary） | L1 | Mach port + launchd | 10.7 引入，现行 | ★★★★★ 官方首选 |
| NSXPCConnection（@protocol / NSXPCInterface / 代理 / exported object） | L1 | 同上 + NSInvocation 序列化 | 10.8 引入，现行 | ★★★★★ |
| CFMessagePort / CFMachPort | L1 | CFRunLoopSource 包装 port | 现行，但沙箱受限 | ★★ |
| NSMachPort / NSPort / NSPortMessage / NSSocketPort / NSMessagePort | L1 | ObjC 包装 | 现行（部分 Legacy） | ★★ |
| Distributed Objects：NSConnection / NSDistantObject / NSProtocolChecker | L1 | port + NSInvocation | **Deprecated/Legacy** | ★ 禁用 |
| NSMachBootstrapServer / NSMessagePortNameServer / NSSocketPortNameServer | L2 | 名字服务 | **Legacy** | ★ 禁用 |
| NSDistributedNotificationCenter（分布式通知） | L0/L1 | 经协定后台（distnoted） | 现行但受限 | ★★ |
| Apple Events / AppleScript / NSAppleEventDescriptor / sdef | L0 | Apple Event Manager（AESend 等） | 现行（自动化） | ★★★（脚本化场景） |
| Pasteboard（NSPasteboard / UTI） | L0 | 粘贴板服务（pbs） | 现行 | ★★★（数据交换） |
| pipe / FIFO | L3-BSD | 内核管道缓冲 | 现行（POSIX） | ★★★★ |
| AF_UNIX / AF_UNIX 报文 / 抽象（macOS 无 Linux 抽象命名空间） | L3-BSD | socket inode | 现行 | ★★★★ |
| SysV SHM / POSIX shm_open / mmap MAP_SHARED | L3-BSD | vm_object | 现行 | ★★★ |
| kqueue / EVFILT_USER / EVFILT_MACHPORT / EVFILT_PROC | L3-BSD | kqueue | 现行 | ★★★（等待/通知） |
| POSIX mq / sem / pthread 共享 | L3-BSD | — | **○ POSIX mq 不可用**（无 `<mqueue.h>`/`mq_open`，CI 实证 `__has_include(<mqueue.h>)==0`）；未命名信号量 `sem_init` 返回 **ENOSYS**（CI 实证），仅 named sem 且已标 deprecated；pthread 共享同步（shm + `PTHREAD_PROCESS_SHARED`）可用 | ○（mq/sem_init）/ ★★（pthread 共享） |
| App Sandbox：mach-lookup / XPC 沙箱 / 责任进程约束 | 横切 | MACF/Sandbox（Seatbelt）策略 | 现行 | 强制 |

（正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）
*图 1：macOS IPC 机制全景观（mermaid，5 要素：节点=机制、边=承载关系、颜色=弃用状态、方向=依赖、注释=版本）。数据来源：Apple Mach Overview 归档、XPC 官方文档 [1][2]。*

---

## 2. XNU 双栈成因与 Mach 原语（L3 核心机制）

**XNU 的同址混合内核结构决定了 port/fd 双栈，而非两套可互换的 API。** Mach 3.0 提供任务/线程、地址空间与基于 port 的单向通信；BSD 提供进程模型、文件描述符、socket、管道、信号与权限；IOKit 提供驱动对象模型。三者在同一内核地址空间协作，故同一进程既持有 `ipc_space`（port 名字空间）又持有 `fd` 表。但两栈**结构不同且互不直通**：port right 存于任务的 `ipc_space`/`ipc_entry`，fd 存于 BSD fd 表；`mach_port_t` **不能**被 `poll`/`select` 观察（CI 实证），kqueue 观察 port 走 `EVFILT_MACHPORT`（§6）；fd↔port 的转换需显式 API（fileport SPI，见 §6）。**安全语义也不互通**：port 受 port right 能力约束，fd 受 POSIX 权限与 MACF 标签约束。

### 2.1 port 与 port right 能力模型（L3 纯结构化）

| 固定字段 | 内容 |
|---|---|
| API 范式与形态 | `mach_port_allocate` 创建 port；`mach_msg` 收发；权利类型 `MACH_PORT_RIGHT_SEND / RECEIVE / SEND_ONCE / PORT_SET / DEAD_NAME` |
| 命名与发现 | port 名（`mach_port_name_t`）是**任务局部**整数，非全局名；全局名由 launchd 引导命名空间注册 |
| 数据类型与消息边界 | 消息由 header + typed descriptor 组成；**保留消息边界**，无字节流语义；内核按 header 中 `msgh_size` 校验 |
| 生命周期 | receive right 唯一持有者决定 port 生命；send right 可复制；port 销毁后名字变为 dead-name |
| 端点与内核对象抽象 | 端点 = port；内核对象 = `ipc_port`（含消息队列、接收者、权利计数、seqno） |
| 命名空间/权限域 | `ipc_space`（每任务）；跨任务传递即传递能力 |
| 权限检查点 | 发送：持有 send/send-once right；接收：持有 receive right；内核在 `mach_msg` 路径校验 right 与 seqno |
| 内核对象与数据结构 | `ipc_port`（消息队列、等待队列、disabled 位）、`ipc_space`（名字→entry 表）、`ipc_kmsg`（内核消息缓冲） |
| 消息队列/环形缓冲 | 每个 port 一条**单向队列**（默认有界，qlimit 可设，CI 实证默认 5）；满队列时 send **默认阻塞**（CI 实证 `MACH_MSG_TIMEOUT_NONE` 满队列发送无限阻塞）；带超时发送返回 `MACH_SEND_TIMED_OUT`；SDK 26 头文件**未定义** `MACH_SEND_Q_FULL`/`MACH_SEND_WOULD_BLOCK`（CI 实证，§10-13） |
| 拷贝与映射路径 | 内联数据：一次拷贝（用户→内核→用户）；OOL 描述符：`MACH_MSG_VIRTUAL_COPY`/`PHYSICAL_COPY` 走 `vm_map_copy`，大块可用 COW 映射，避免第二次拷贝 |
| 阻塞唤醒与等待队列 | 空队列接收者进入 port 的接收等待队列；满队列发送者进入发送等待队列；`MACH_RCV_TIMEOUT`/`MACH_SEND_TIMEOUT` 可控 |
| 状态迁移与故障模式 | 创建→活动→销毁；持有 receive right 的任务退出→port 销毁，对端 send 得到 `MACH_SEND_INVALID_DEST`；send-once 消费后自动失效；`MACH_NOTIFY_DEAD_NAME` 等死亡通知（CI 实证：port 销毁时送达 PORT_DELETED/PORT_DESTROYED/DEAD_NAME 家族通知） |
| 身份校验强度 | 能力语义本身是强身份（谁持有 right 谁可发），但**不携带调用者代码身份**，需上层补充 |
| 攻击面 | port 名猜测（缓解来自名字中的**世代号 generation number** 位；`seqno` 是消息序号，与防猜测无关）、权利泄露（send right 被误传）、OOL 内核堆漏洞（历史 `vm_map_copy` 利用面） |
| 官方推荐度 | 内核/系统层；第三方不应直接用 |

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 2：port right 能力模型——接收权利唯一、发送权利可复制经 IPC 传递。数据来源：Apple Mach Overview 归档 [1]。*

**port right 是「能力」而非「权限位」，这是与 Unix 权限模型的根本分歧。** 官方原文明确：持有 sending right 即表示可以以规定方式操纵该对象，port right 所有权是 Mach 内部的基础安全机制；port right 可经 IPC 在任务间 copy/move，从而传递能力 [1]。由此推出三条工程结论：(1) **接收权利不可复制**，一个 port 只能有一个接收者，这决定了「服务=单接收端」的 Reactor 模型；(2) **发送权利可复制**，天然支持一对多通知与「把服务端口交给第三方」的委托；(3) port 名是任务局部的，因此**跨任务命名必须借助 launchd**，这是 bootstrap 存在的理由。

### 2.2 mach_msg 与 OOL：拷贝次数与消息边界

**内联小数据走「双拷贝」，线外 OOL 走「拷贝+映射」，COW 是第三态。** 内联数据随消息体在发送时由内核从用户空间拷入 `ipc_kmsg`，接收时再拷出，共 2 次拷贝；OOL 描述符（`mach_msg_ool_descriptor_t` / `mach_msg_ool_ports_descriptor_t`）携带地址与大小，内核按 `copy` 选项选择物理拷贝、虚拟拷贝（`vm_map_copy`，页表级映射）或只读 COW——接收方读时不产生整块拷贝，仅写时触发缺页复制。port 数组 OOL（ool_ports）可一次传递多个权利，是 XPC 传递 fd/port 的底层依据。消息大小上限与队列深度由内核参数约束，超限即阻塞或超时返回。

### 2.3 MIG：Mach 的 IDL

MIG（`mach_interface_generator`）把 `.defs` 接口描述编译为客户端/服务端桩，是 Mach 的 IDL 层；它把参数编码为 mach_msg 并自动处理 port right 的传递语义（`in`/`out`/`inout` 对应 copy/move）。MIG 在 macOS 上主要用于系统私有框架（如 `IOKit` 用户态接口、各种系统守护的私有接口），第三方几乎不使用。类型系统为 C 结构体 + 定长数组，无版本容忍，向前兼容靠 `msgh_id` 分派。

---

## 3. launchd 引导命名空间与服务生命周期（L2）

**launchd 把「字符串服务名」解析为「port right」，并托管按需启动与崩溃重启，这是 macOS 服务模型的地基。** 每个用户登录会话、每个 GUI 会话、每个 Mach 引导会话都有自己的 bootstrap namespace；`launchd`（pid 1）持有全局命名空间，`bootstrap_look_up` / `bootstrap_register`（已废弃，改由 launchd plist 的 `MachServices` 声明）完成名字↔port 绑定。XPC service（bundle 内 `Contents/XPCServices`）由 launchd 按 plist 中的 `MachServices` 与 `BundleProgram` 按需拉起。

| 固定字段 | 内容 |
|---|---|
| API 范式 | launchd plist 声明（`MachServices` / `ProgramArguments` / `KeepAlive` / `RunAtLoad`）+ `bootstrap_look_up`（C） |
| 命名与发现 | 反向 DNS 全局名（`com.example.svc`）；沙箱内只能用 `local-name`（同 app group）或经 `mach-lookup` 例外声明的 `global-name` |
| 类型与边界 | 名字→send right；无载荷，纯命名服务 |
| 生命周期 | 由 launchd 托管：首次 lookup/连接触发按需启动；空闲回收（内部策略，非官方明示固定值）；崩溃后按 `KeepAlive`/`ThrottleInterval` 重启 |
| 权限检查点 | launchd 校验请求者是否具备该 service 的 lookup 权限；沙箱进程受 `mach-lookup` 例外表约束 |
| 故障模式 | 名字冲突（先注册者胜）、service 崩溃循环被 throttle、lookup 返回 `BOOTSTRAP_UNKNOWN_SERVICE` |
| 身份校验 | 名字本身无密码学身份；真实身份需在连接建立后用 audit token / 代码签名要求补强 |

（正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）
*图 3：launchd 引导命名空间把名字解析为 port right 并托管 service 生命周期（dot，5 要素：节点=组件、边=解析/通信、方向=能力流向、标签=动作、注记=托管语义）。数据来源：Apple XPC 官方文档 [2]。*

**按需启动与崩溃重启是 launchd 的差异化价值，也是「无状态服务」假设的来源。** 因为 service 可被随时回收与重启，一切状态必须外置（磁盘/共享内存/主进程），不能依赖进程内全局变量；这也是 XPC service 被设计为「无状态工作者」的成因。

---

## 4. XPC（C API）与 NSXPCConnection（L1）

### 4.1 XPC C API

| 固定字段 | 内容 |
|---|---|
| API 范式 | `xpc_connection_create_mach_service`（具名）/ `xpc_connection_create`（匿名）/ listener（`xpc_listener*`）；`xpc_dictionary_create` 作为载荷；`xpc_connection_send_message_with_reply` 异步 |
| 命名与发现 | Mach service 名（launchd plist `MachServices`）；匿名连接经已传递的 endpoint（`xpc_endpoint_t`） |
| 数据类型 | `xpc_object_t` 派生：dictionary/array/string/int64/double/data/date/uuid/bool/null + fd（`xpc_fd_create`）+ endpoint；**保留消息边界**（一个 dictionary = 一个逻辑消息） |
| 生命周期 | 连接由创建者持有；service 由 launchd 托管；`xpc_release` 引用计数；连接失效触发 `XPC_ERROR_CONNECTION_INVALID`/`TERMINATION_IMMINENT` 事件 |
| 端点抽象 | 连接端点 = 一对 port；endpoint 可经消息传递实现「委托式」三方通信 |
| 命名空间/权限域 | 沙箱：仅声明过的 `mach-lookup` global-name 或同 group local-name |
| 权限检查点 | `xpc_connection_set_peer_code_signing_requirement`（12.0+）、`set_peer_lightweight_code_requirement`（14.4+）、`xpc_peer_requirement_t` + `xpc_connection_set_peer_requirement` / `xpc_listener_set_peer_requirement`（26.0+）；`xpc_connection_get_audit_token`（私有/半公开） |
| 拷贝与映射 | dictionary 序列化为 xpc 内部格式经 mach_msg 发送；大数据用 `xpc_data` 或 fd/OOL 传递以避免拷贝 |
| 阻塞唤醒 | 以异步为主（dispatch queue 回调）；另有同步变体 `xpc_connection_send_message_with_reply_sync`（官方存在，不建议主线程使用） |
| 状态迁移 | created → connecting → connected → invalidated；service 崩溃→客户端收到 invalid 事件→可重连 |
| 优缺点 | 优点：launchd 托管、沙箱友好、异步、支持 fd/endpoint 传递；缺点：C API 冗长、无内建版本容忍 |
| 适用场景 | 系统级守护/代理、特权 helper、需要跨越沙箱边界的服务 |
| 复杂度/维护 | 实现中等、维护低 |
| 可观测性 | `launchctl list`、`launchctl print`、`log show --predicate 'subsystem == "com.apple.xpc"'`、spindump/样本 |
| 身份校验 | audit token 级（不可伪造的进程唯一标识），叠加代码签名要求可达强身份 |
| 官方推荐度 | ★★★★★，10.7 引入 [3] |

### 4.2 NSXPCConnection

| 固定字段 | 内容 |
|---|---|
| API 范式 | ObjC/Swift：`initWithMachServiceName:options:`、`remoteObjectProxy`/`remoteObjectProxyWithErrorHandler`、`exportedObject`、`exportedInterface`、`setCodeSigningRequirement:` |
| 类型系统/IDL | **@protocol 充当 IDL**；`NSXPCInterface` 声明方法参数类型与允许的类白名单（`setClasses:forSelector:argumentIndex:ofReply:`）；代理（proxy）对象实现远端调用 |
| 命名与发现 | 同 XPC；`NSXPCConnectionOptions`（`Privileged` 等） |
| 消息边界 | 一次方法调用 = 一条消息；`NSInvocation` + `NSPortCoder`/`NSKeyedArchiver` 序列化（**远端对象需 NSSecureCoding**） |
| 生命周期 | 连接对象由调用方强引用；失效后需重建；service 由 launchd 托管 |
| 权限检查点 | `-listener:shouldAcceptNewConnection:`（旧式手动校验）+ `setCodeSigningRequirement:`（13.0+，官方 Availability 明示 macOS 10.8+/13.0+ 分属类与该方法）[4] |
| 拷贝与映射 | 参数按值拷贝（序列化）；大块数据建议用 `NSData` 经 OOL 或改用 fd/shm 避免多次拷贝 |
| 故障模式 | 协议不匹配抛异常；连接失效后调用走 error handler；`NSXPCInterface` 未声明的类导致解码失败 |
| 身份校验强度 | 同 XPC C；ObjC 侧 API 晚一版（13.0）才提供 |
| 弃用/支持 | 现行，macOS 10.8+ [4] |

**NSXPCConnection 的「协议即 IDL」是它相对 XPC C 的核心价值，但也是类型安全假象的来源。** `@protocol` 只描述方法签名，`NSXPCInterface` 才约束可序列化类；未显式白名单的类会在解码期失败而非编译期报错，实际维护成本集中在接口演进与白名单同步。

（正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）
*图 4：XPC 连接建立、身份校验与托管生命周期（mermaid，5 要素：参与者、消息、分支、注释、注记）。数据来源：Apple XPC 概览 [2]、NSXPCConnection 文档 [4]。*

---

## 5. 框架层封装：CFMessagePort / NSMachPort / DO / 通知 / Apple Events / Pasteboard

**CFMessagePort 与 NSMachPort 是 Mach port 的「半封装」，Distributed Objects 则是被官方放弃的「透明远程消息」路线。** CFMessagePort（`CFMessagePortCreateLocal/Remote`）把 port 包成 RunLoop 源，回调式处理定长/不定长 CFData；NSMachPort 是 Foundation 的 ObjC 包装，配合 `NSPortMessage` 与 `NSPortDelegate` 实现请求-应答。二者均保留消息边界，均无 IDL，均需自行处理身份。

Distributed Objects（`NSConnection`、`NSDistantObject`、`NSProtocolChecker`）把 ObjC 消息透明转发到远端：客户端拿到 `NSDistantObject` 代理，调用即编码 `NSInvocation` 经 port 发送，服务端 `NSProtocolChecker` 限制可暴露选择器。它被弃用的直接原因是**安全与健壮性**：透明代理让类型/生命周期/异常跨域极难推理，且缺乏基于代码签名的身份校验，历史漏洞密集。

| 机制 | 命名/发现 | 边界与类型 | 生命周期 | 校验 | 状态 |
|---|---|---|---|---|---|
| CFMessagePort | bootstrap 名 / 匿名 | CFData，消息边界保留 | RunLoop 源，手动失效 | 无内建 | 现行，沙箱受限 |
| NSMachPort / NSPortMessage | NSMachBootstrapServer（Legacy） | 原始字节 + port | 手动 | 无 | 现行但 Legacy 命名路径 |
| NSConnection / NSDistantObject | NSConnection 注册名 | NSInvocation 编码 | 引用计数 + 连接失效 | NSProtocolChecker 仅限制选择器 | **Deprecated/Legacy** |
| NSDistributedNotificationCenter | 通知名（字符串） | userInfo 字典（属性列表可编码） | 进程存活期 | 无强身份 | 现行但受限、不可靠投递 |
| Apple Events | Apple Event Manager / sdef 术语 | AEDesc（类型化描述符） | 会话式 | TCC + 自动化授权 | 现行（脚本化） |
| NSPasteboard | 命名粘贴板（一般/查找/拖放） | UTI 类型 + 多种表示 | 系统粘贴板服务托管 | TCC（部分读取） | 现行 |

**分布式通知是「尽力而为」的广播，不适合作为可靠控制通道。** 它经 `distnoted` 转发，投递不保证、无序列号、无回执，且沙箱下需 mach-lookup 服务名例外（如 `com.apple.distributed_notifications@1v3`，版本化后缀随系统版本变化）；适合「偏好变更广播」这类幂等提示，不适合状态同步。

**Apple Events 与 Pasteboard 是「语义层 IPC」：它们传输的是意图与数据，而非能力。** Apple Events 的 `AEDesc` 类型系统与 `sdef` 术语表构成事实 IDL，支持 `reply` 事件实现请求-应答；其身份校验依赖 TCC 的自动化权限，历史上是 TCC 绕过高发区。Pasteboard 以 UTI 多表示承载同一数据的多种编码，承诺（promise）机制允许延迟渲染，本质是「经系统服务的共享内存/拷贝」而非直连。

---

## 6. BSD-POSIX 继承栈与沙箱约束（L3-BSD / 横切）

**BSD 栈与 Mach 栈是「同址双栈」而非上下层关系：选择取决于是否需要能力语义与 launchd 托管。** pipe/FIFO 提供字节流、无消息边界、无命名服务（FIFO 有路径名）；AF_UNIX 提供字节流与报文（`SOCK_DGRAM` 保留边界）两种语义，可用 SCM_RIGHTS 传递 fd（含 port 转换后的 fd），是唯一能传递能力的 BSD 机制；SysV/POSIX 共享内存 + `mmap` 提供零拷贝共享但需自配同步（信号量/互斥）；kqueue 的 `EVFILT_MACHPORT` 把 Mach port 纳入 BSD 等待模型，`EVFILT_USER` 提供用户态事件。

| 机制 | 边界 | 命名 | 拷贝 | 身份 | 适用 |
|---|---|---|---|---|---|
| pipe/FIFO | 无（字节流） | 路径（FIFO）/继承 | 内核缓冲拷贝 | 无 | 父子进程、shell 管线 |
| AF_UNIX | 可选（DGRAM） | 文件系统路径 | 内核拷贝；SCM_RIGHTS 传 fd | **LOCAL_PEERCRED**（`struct xucred`：uid/gid）+ **LOCAL_PEERPID**（pid；CI 实证两宏均存在）；无 `SO_PEERCRED`（CI 实证未定义）、无 `LOCAL_PEEREID`/`struct unpcbid`（FreeBSD 专属，CI 实证不存在） | 本机 C/S、传 fd |
| shm/mmap | 无（共享区） | shm 名 / 文件 | 零拷贝 | 无 | 大数据、高频交换 |
| kqueue | 事件 | — | — | — | 多路等待、port 合并 |

**App Sandbox 把「能否 lookup 某 Mach 名」变成白名单决策，mach-lookup 例外是沙箱 IPC 的总开关。** 沙箱配置以 `(allow mach-lookup (global-name "...") (local-name "..."))` 形式授予；`com.apple.security.temporary-exception.mach-lookup.global-name` 为临时例外（App Store 审核不友好）。XPC service 自身的沙箱由 plist 的 `com.apple.security.*`  entitlement 决定，父 App 与 XPC service 可拥有不同沙箱，形成「最小权限分区」。Ventura 13 引入 **launch constraints（启动约束）**、Sonoma 14 引入 **environment constraints（环境约束）**，二者由内核与 launchd 在系统级限制「谁可以启动/替换某个责任进程」，与 XPC 的客户端校验互补：前者约束「服务由谁拉起」，后者约束「谁可以连进来」。

---

## 7. 深入事件一：Distributed Objects / NSConnection 的弃用与 XPC 替代

**时间线**：1990s NeXTSTEP/OPENSTEP 时代随 Foundation 引入 → Mac OS X 10.0 继承 → 10.5/10.6 沙箱（Seatbelt）与 GCD（libdispatch）奠基 → **10.7 XPC 引入**（后成官方推荐路线）→ 后续版本文档把 `NSConnection`/`NSDistantObject`/`NSProtocolChecker`/`NSMachBootstrapServer` 标注为 Deprecated/Legacy，推荐路径为 XPC/NSXPCConnection。

**官方原话与理由（逐字）**：Mach Overview 归档指出 port right 所有权是 Mach 的基础安全机制 [1]；XPC 官方页将 XPC 定义为轻量 IPC 机制并由 launchd 管理生命周期 [2]。DO 的弃用说明并未给出单一“弃用声明长文”，而是在各 API 参考页以 Deprecated/Legacy 标签呈现，并配合「使用 XPC 代替」的指导；本报告未检索到 Apple 单独发布的 DO 弃用白皮书，故「官方明示」限定为「API 参考页标注 + 推荐 XPC」，更细的理由属于**合理推断（需验证）**。

**技术根因（推断，证据链闭合）**：(1) 透明远程消息抹平了本地/远程边界，导致调用语义（阻塞、异常、生命周期）不可推理；(2) 代理对象支持“把本地对象 exported 给远端”，等于把方法调用面直接暴露给不可信客户端，历史上成为提权跳板；(3) 仅靠 `NSProtocolChecker` 的选择器白名单无法表达“谁可以调用”，缺少代码签名/责任进程维度；(4) 无法与 App Sandbox/launchd 托管模型协同。

**替代方案**：C/S 型 → XPC C API 或 NSXPCConnection；需要“对象式”远程调用 → NSXPCConnection 的 `exportedInterface`/`remoteObjectProxy`（协议即 IDL、可被沙箱与责任进程约束）；跨机 → 走网络协议而非 DO（DO 的 NSSocketPort 跨机路径风险最高）。

**存量系统风险**：仍在使用 DO 的旧框架（部分第三方 SDK、旧版系统组件）在沙箱与强化运行时下易失效；升级路径需把 `NSConnection` 服务端改写为 XPC listener，并把“选择器白名单”升级为“协议 + 代码签名要求”。

---

## 8. 深入事件二：从 PID 到代码签名要求 / audit token 的客户端校验迁移

（正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）
*图 5：客户端身份校验 API 演进时间线（mermaid，5 要素：版本、API 名、约束类型、分支、注记）。数据来源：Apple Developer 文档 Availability 字段 [3][4]。*

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 6：五级演进（PID → audit token → 代码签名要求 → 轻量代码要求 → requirement 对象）。数据来源：Apple Developer XPC / Foundation 文档 Availability 字段 [3][4]。*

**时间线与官方原话**：`NSXPCConnection` 官方页标注 Availability「macOS 10.8+」，其 `setCodeSigningRequirement:` 的说明为「Sets the code signing requirement for this connection」[4]；XPC C API 的 `xpc_connection_set_peer_code_signing_requirement` 为 macOS 12.0+，`xpc_connection_set_peer_lightweight_code_requirement` 为 14.4+，`xpc_peer_requirement_t` / `xpc_connection_set_peer_requirement` / `xpc_listener_set_peer_requirement` 为 26.0+（前两者在本次调研中对应的官方页面抓取失败，版本信息来自 SDK Availability 标注与发布物推定，标为「待验证（B/C）」；14.4 与 26.0 的具体成员函数名建议以 Xcode 26 SDK 头文件为最终准绳）。

**技术根因**：PID 是**可复用**的内核资源——客户端退出后立即被新进程复用旧 PID，服务端若用 `xpc_connection_get_pid` + `SecCodeCopyGuestWithAttributes(kSecGuestAttributePid)` 做校验，存在 TOCTOU 竞争窗口：攻击者先以合法签名进程连上，再快速换壳，即可绕过白名单。audit token（`audit_token_t`，含 pid+auid+euid+asid 等）由内核在消息路径生成，不可由用户态伪造，且 `asid`（audit session ID）使 PID 复用无法跨会话冒充；代码签名要求（CS requirement）则把“必须是哪个签名标识/团队”直接写进校验，避免白名单字符串匹配被误用。

**替代方案**（按推荐度）：(1) 26.0+ 用 `xpc_peer_requirement_t` + `xpc_listener_set_peer_requirement`（把校验前置到 listener，且支持多要求组合）；(2) 14.4+ 用 lightweight code requirement（避免完整签名求值开销）；(3) 12.0+/13.0+ 用 `set_peer_code_signing_requirement` / `NSXPCConnection setCodeSigningRequirement:`；(4) 最低成本：改用 audit token（`xpc_connection_get_audit_token` + `SecCodeCopyGuestWithAttributes(kSecGuestAttributeAudit)`）。

**存量系统风险**：大量第三方特权 Helper（VPN、清理工具、企业终端）仍以 `SecCodeGuestAttributePid` 校验，已被公开利用链反复命中（CVE 级别的 XPC 提权长期高发）；升级时需把校验逻辑整体替换为 requirement API，并注意“校验必须覆盖每一条特权方法入口”而非只在 `shouldAcceptNewConnection:` 做一次。

---

## 9. 版本轴：10.7 → 27 Golden Gate（含最新补丁号）

| 版本 | 营销名 | 最新补丁（2026-12-22） | 关键 IPC 锚点 |
|---|---|---|---|
| 10.7 | Lion | 10.7.5 | XPC C API 引入 |
| 10.8 | Mountain Lion | 10.8.5 | NSXPCConnection 引入 |
| 10.9 | Mavericks | 10.9.5 | — |
| 10.10 | Yosemite | 10.10.5 | — |
| 10.11 | El Capitan | 10.11.6 | SIP 引入，影响特权 helper 布局 |
| 11 | Big Sur | 11.7.11 | 统一版本号起点；签名强制（Apple Silicon） |
| 12 | Monterey | 12.7.6 | `xpc_connection_set_peer_code_signing_requirement`（12.0） |
| 13 | Ventura | 13.7.8 | `NSXPCConnection setCodeSigningRequirement`（13.0）；launch constraints |
| 14 | Sonoma | 14.8.10 | environment constraints；14.4 lightweight code requirement |
| 15 | Sequoia | 15.8.5 | — |
| 26 | Tahoe | 26.7.5 | 与年份对齐的统一版本号（2025 年发布） |
| 27 | Golden Gate | **27.3.1** | `xpc_peer_requirement_t` / `xpc_listener_set_peer_requirement`（26.0+ 标称，需以 SDK 为准） |

**版本编号的关键纠偏**：macOS 26（Tahoe）与 27（Golden Gate）是**与年份对齐的统一版本号**，不是 Windows 26H2 式的半年功能通道；其补丁节奏为「大版本 + 小版本 + 安全补丁」，例如 27.3.1 距 27.3 仅一周，属于安全回归修复 [5]。官方支持页现列出 27 Golden Gate 27.3.1、Tahoe 26.7.5、Sequoia 15.8.5、Sonoma 14.8.10、Ventura 13.7.8、Monterey 12.7.6、Big Sur 11.7.11 [5]。

### 9.1 史前遗产简表（10.0–10.6，不深入）

| 版本 | IPC 相关 |
|---|---|
| 10.0 Cheetah | 继承 NeXTSTEP 自有、基于 Mach port 的 DO（DO 是 NeXT 自有技术，与 GNOME 的 ORBit/CORBA 无关）、Apple Events（源自 Mac OS Classic 的 Apple Event Manager，1980s 末 System 7 时代） |
| 10.1–10.3 | DO 成熟，CFMessagePort 随 Carbon/CF 引入 |
| 10.4 Tiger | launchd 引入（取代 xinetd/部分 init.d），引导命名空间成型 |
| 10.5 Leopard | Seatbelt 沙箱（MACF 首个完整实现） |
| 10.6 Snow Leopard | libdispatch（GCD）引入，XPC 的异步基石 |

### 9.2 四类支持状态定义

本报告用「官方明示 / 发布物推定 / 待验证 / 已弃用」四类：官方明示=Apple 文档或支持页直接写明；发布物推定=由 SDK/发布说明/头文件版本标注推得；待验证=仅有第三方或镜像源佐证；已弃用=文档显式 Deprecated/Legacy。

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 7：macOS IPC 安全与 API 版本锚点（10.7 → 27 Golden Gate）。数据来源：Apple 支持页 HT201260/109033、Apple Developer 文档 [3][4][5]。*

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 8：macOS IPC 分层（L3 内核原语 → L0 语义层）。数据来源：Apple Mach Overview 归档、XPC 官方文档 [1][2]。*

---

## 10. 大纲偏差与修正建议（关键章节）

> 每条给出：大纲位置与原文断言 → 实际核验结果（含官方 URL）→ 修正建议。

| # | 大纲位置 | 原文断言（摘要） | 实际核验结果 | 修正建议 |
|---|---|---|---|---|
| 1 | 0.2 | 官方支持页基准列出的最新版本为「macOS 27 Golden Gate 27.2.1」 | 2026-12-22 官方页列出 **27.3.1**；同页列 Tahoe 26.7.5、Sequoia 15.8.5、Sonoma 14.8.10、Ventura 13.7.8 [5] | 改为 27.3.1；并注明该页会随时滚动更新，正文应记录「核验日期」 |
| 2 | 0.5 | 版本轴 10.7→11→…→26 Tahoe→27 Golden Gate，含各版本最新补丁号 | 26= Tahoe（2025）、27=Golden Gate；**与年份对齐的统一版本号，不是 Windows 半年通道**；11 Big Sur 才是统一编号起点 | 在版本轴加「编号规则」脚注，区分 10.x 旧式与 11+/26+ 新式 |
| 3 | 4.x / 8.2 | XPC 引入 10.7、NSXPCConnection 10.8 | 官方 Availability：NSXPCConnection macOS **10.8+** [4]；XPC C API 10.7 为官方发布物推定（本次未抓到 XPC 框架页的 Availability 字段） | 保留结论，但把 XPC C API 10.7 标注为「发布物推定（B）」，NSXPCConnection 10.8 标「官方明示（S）」 |
| 4 | 9 清单第 5 条 | （大纲原文未提供，按常见写法）把「audit token / 代码签名要求」并列为同一代机制 | audit token（内核不可伪造的进程标识）与 code signing requirement（签名表达式求值）是**两代不同抽象**；API 上 C 侧 12.0、ObjC 侧 13.0、14.4 轻量要求、26.0 requirement 对象 | 拆成五级时间线，标注各自 Availability，避免“同一代”误读 |
| 5 | 12.2.2 | URL `https://support.apple.com/zh-cn/HT201260` | 该地址**仍可访问**，已重定向/迁移至现行页面（现行 ID 109033），标题「确定你的 Mac 使用的是哪个 macOS 版本」，内容与旧 HT201260 一致 [5] | 正文同时保留旧 ID 与现行 ID，注明「旧 ID 仍有效但会跳转」 |
| 6 | 12.2.2 | URL `https://developer-rno.apple.com/library/archive/.../Mach/Mach.html` | `developer-rno.apple.com` 为区域镜像域名；**官方规范域名为 `developer.apple.com`**，归档页 `/library/archive/documentation/Darwin/Conceptual/KernelProgramming/Mach/Mach.html` 可访问且内容完整 [1] | 全部改为 `developer.apple.com` 的 archive 路径，镜像域名仅作备用 |
| 7 | 12.2.2 | Creating XPC Services 归档页 | 该页内容已并入 XPC 概览与「Creating XPC Services」现代文档（`developer.apple.com/documentation/xpc` 等），旧 archive 路径可能 404 | 以 `developer.apple.com/documentation/xpc` 为权威入口，旧路径标「可能失效」 |
| 8 | 13.x（大纲称 Ventura 13 起鼓励改用代码签名要求/audit token，并提供 xpc_connection_set_peer_*_requirement 系列） | 该概括**不准确**：`xpc_connection_set_peer_code_signing_requirement` 为 **macOS 12.0+**；NSXPCConnection 的 `setCodeSigningRequirement:` 才是 13.0+；14.4 才有 lightweight；26.0 才有 `xpc_peer_requirement_t` 系列 | 删去「Ventura 13 起鼓励」的整体化表述，改为分级时间线：12.0（C）→13.0（ObjC+启动约束）→14.0（环境约束）/14.4（轻量）→26.0（requirement 对象） |
| 9 | 13.3.1 | 术语表：Mach Port Right / Bootstrap Namespace / Audit Token / Code Signing Requirement / MACF / OOL / Thread Migration | 建议译名与简介修正见下表 | 按表替换 |

### 10.1 术语表修正（13.3.1）

| 术语 | 建议中文译名 | 准确简介 | 常见误译/误解 |
|---|---|---|---|
| Mach Port Right | Mach 端口权利 | 对 port 的**能力**凭证，分 send/receive/send-once/port-set/dead-name；接收权利唯一、发送权利可复制传递 | 误作「端口权限位」；它不是 ACL 位，而是可传递能力 |
| Bootstrap Namespace | 引导命名空间 | launchd 持有的「字符串服务名 → send right」映射，按会话/用户隔离 | 误作「DNS 式全局命名」；它是任务局部名空间之上的命名服务 |
| Audit Token | 审计令牌 | 内核生成的 `audit_token_t`（含 pid/uid/gid/asid 等），不可用户态伪造，用于标识连接对端 | 误作「审计日志令牌」；其价值在于抗 PID 复用 |
| Code Signing Requirement | 代码签名要求 | 表达式化的签名约束（如 `anchor apple generic and identifier "com.foo"`），由内核/框架求值 | 误作「签名白名单」；它是可组合的断言语言 |
| MACF | 强制访问控制框架（Mandatory Access Control Framework） | 内核策略框架，Sandbox(Seatbelt)、SIP 等均基于它 | 误作「MAC 地址过滤」 |
| OOL | 线外（Out-Of-Line）描述符 | mach_msg 中携带大块数据的描述符，走 vm_map_copy/COW，避免内联双拷贝 | 误作「越界（out-of-line）代码」 |
| Thread Migration | 线程迁移 | Mach 3.0 原语：线程可在任务间迁移；macOS 实际未开放给第三方 | 与「线程调度迁移」混淆；它是 Mach 的进程模型特性，非调度行为 |

---

## 11. 机制选型与工程建议

**结论：新代码默认走 XPC C 或 NSXPCConnection，其余机制只在明确约束下使用。** 需要 launchd 托管、跨沙箱、特权 helper → XPC C API（26.0+ 用 `xpc_peer_requirement_t`）；ObjC/Swift 项目且需要「对象式」调用 → NSXPCConnection；父子进程简单数据流 → pipe；需要传 fd 且不想用 Mach → AF_UNIX + SCM_RIGHTS；大数据高频 → mmap/shm + 自配同步；仅需等待/合并事件 → kqueue `EVFILT_MACHPORT`；脚本化/自动化 → Apple Events；用户可见数据交换 → Pasteboard。**禁止新代码使用**：DO/NSConnection/NSMachBootstrapServer（已弃用）、`bootstrap_register`（由 launchd plist 取代）、以 PID 为唯一依据的身份校验。

**身份校验的最低合规基线**：至少使用 audit token；推荐 12.0+/13.0+ 的 code signing requirement API；26.0+ 用 requirement 对象把校验下沉到 listener；校验必须覆盖**每条**特权方法入口，不能只做一次连接级检查；对「Apple 签名即信任」（`anchor apple`）的宽松要求要保持警惕——它被多个 TCC 绕过漏洞利用过。

---

## 12. 引用来源

[1] https://developer.apple.com/library/archive/documentation/Darwin/Conceptual/KernelProgramming/Mach/Mach.html
> "With the exception of the task’s virtual address space, all other Mach resources are accessed through a level of indirection known as a port."

[2] https://developer.apple.com/documentation/xpc
> "XPC provides a lightweight mechanism for basic interprocess communication... The `launchd` system daemon manages these services, launching them on demand, shutting them down when idle, and restarting them if they crash."

[3] https://developer.apple.com/documentation/xpc/xpc_connection_set_peer_code_signing_requirement(_:)
> （本次抓取失败，页面需登录或已迁移；Availability 为 macOS 12.0+，依据 SDK 头文件与发布物推定，标为「待验证」）

[4] https://developer.apple.com/documentation/foundation/nsxpcconnection
> "iOS 6.0+iPadOS 6.0+Mac Catalyst 13.1+macOS 10.8+... Sets the code signing requirement for this connection."

[5] https://support.apple.com/zh-cn/HT201260
> "macOS 27 Golden Gate 27.3.1 / macOS Tahoe 26 26.7.5 / macOS Sequoia 15 15.8.5 / macOS Sonoma 14 14.8.10"（现行页面 ID 109033，旧 ID 仍跳转有效）

[6] https://developer.apple.com/documentation/xpc/xpc_connection_set_peer_lightweight_code_requirement(_:)
> （本次抓取失败；Availability 为 macOS 14.4+，依据 SDK 头文件与发布物推定，标为「待验证」）

[7] https://developer.apple.com/documentation/xpc/xpc_peer_requirement_t
> （本次抓取失败；类型为 macOS 26.0+ 引入，标为「待验证」）

[8] https://support.apple.com/zh-cn/109033
> 「确定你的 Mac 使用的是哪个 macOS 版本」——现行支持页，取代 HT201260 的角色。

> 说明：本报告中标注「待验证」的 API 版本，建议以 Xcode 26 SDK 的 `XPC.framework/Headers/*.h` 中 `API_AVAILABLE` 宏为最终准绳；`developer-rno.apple.com` 等镜像域名不作为正文权威来源。

---

## 图组（本档 18 张，编号与关键标注要素）

> 单图标注 5 要素：内核对象、拷贝次数、阻塞/唤醒点、权限检查点、生命周期；跨语法同义规则见《三大系统IPC原理对比专题报告.md》§制图规范。

### L1 主流程图

#### G-M-L1-01｜Mach port / rights / mach_msg｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=ipc_port / ipc_space / 消息队列；拷贝次数=2 次；OOL 走 vm_map_copy 页映射；阻塞/唤醒点=mach_msg 收发阻塞与 MACH_RCV_TIMED_OUT；权限检查点=持有 send right 即能力；无独立 ACL；生命周期=权利引用计数归零、port 销毁转 dead name

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["内核能力型消息传递"]
  end
  subgraph S1["L1 接口层"]
    A["发送任务"]
    B["接收任务"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：port right 经 bootstrap 或消息传递获得"]
    CK["权限检查点：持有 send right 即能力；无独立 ACL"]
    KO["内核对象：ipc_port / ipc_space / 消息队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：消息队列（有界，可设 qlimit）"]
    WK["阻塞/唤醒点：mach_msg 收发阻塞与 MACH_RCV_TIMED_OUT"]
    LF["生命周期：权利引用计数归零、port 销毁转 dead name"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次；OOL 走 vm_map_copy 页映射"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-01｜Mach port / rights / mach_msg｜消息形态：结构化消息（含描述符）｜范式：结构化"]
```

#### G-M-L1-02｜bootstrap / launchd｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=bootstrap port 与 launchd 注册表；拷贝次数=仅控制信息；阻塞/唤醒点=按需启动期间客户端阻塞等待；权限检查点=launchd 引导命名空间与 mach-lookup 沙箱；生命周期=launchd 托管：空闲回收、崩溃重启

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["服务注册与按需启动"]
  end
  subgraph S1["L1 接口层"]
    A["客户端任务"]
    B["服务进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：MachServices 字符串名 → send right"]
    CK["权限检查点：launchd 引导命名空间与 mach-lookup 沙箱"]
    KO["内核对象：bootstrap port 与 launchd 注册表"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：无队列；查询与注册事务"]
    WK["阻塞/唤醒点：按需启动期间客户端阻塞等待"]
    LF["生命周期：launchd 托管：空闲回收、崩溃重启"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：仅控制信息"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-02｜bootstrap / launchd｜消息形态：查询/注册事务｜范式：结构化"]
```

#### G-M-L1-03｜MIG｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=mach_msg 消息与参数块；拷贝次数=2 次；大参数走 OOL；阻塞/唤醒点=同步 RPC 等待回复消息；权限检查点=port right 与消息描述符检查；生命周期=随 port right 与消息生命周期

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["接口桩代码生成"]
  end
  subgraph S1["L1 接口层"]
    A["调用方"]
    B["服务方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：MIG 定义生成的消息 ID"]
    CK["权限检查点：port right 与消息描述符检查"]
    KO["内核对象：mach_msg 消息与参数块"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：结构化参数块"]
    WK["阻塞/唤醒点：同步 RPC 等待回复消息"]
    LF["生命周期：随 port right 与消息生命周期"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次；大参数走 OOL"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-03｜MIG｜消息形态：结构化请求/回复消息｜范式：结构化"]
```

#### G-M-L1-04｜XPC（C API）｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=xpc_connection_t / xpc_object_t 字典；拷贝次数=2 次；xpc_shmem 走共享映射；阻塞/唤醒点=异步 handler 与连接失效通知；权限检查点=代码签名要求、entitlement 与沙箱 mach-lookup；生命周期=launchd 托管 + 连接引用计数

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["结构化字典消息与特权助手"]
  end
  subgraph S1["L1 接口层"]
    A["客户端连接"]
    B["listener / 服务"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：服务名经 launchd 解析，或 listener endpoint"]
    CK["权限检查点：代码签名要求、entitlement 与沙箱 mach-lookup"]
    KO["内核对象：xpc_connection_t / xpc_object_t 字典"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：连接消息队列 / reply 队列"]
    WK["阻塞/唤醒点：异步 handler 与连接失效通知"]
    LF["生命周期：launchd 托管 + 连接引用计数"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次；xpc_shmem 走共享映射"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-04｜XPC（C API）｜消息形态：字典化结构化消息｜范式：结构化"]
```

#### G-M-L1-05｜NSXPCConnection｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=NSXPCInterface 与远程对象代理；拷贝次数=2 次（封送后经 XPC/Mach 通道）；阻塞/唤醒点=异步代理与错误 handler 唤醒；权限检查点=setCodeSigningRequirement（13.0+）与 entitlement；生命周期=连接 invalidate/suspend 与引用计数

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["对象式远程方法调用"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["导出对象方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：serviceName / machServiceName / listenerEndpoint"]
    CK["权限检查点：setCodeSigningRequirement（13.0+）与 entitlement"]
    KO["内核对象：NSXPCInterface 与远程对象代理"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：封送调用与回复队列"]
    WK["阻塞/唤醒点：异步代理与错误 handler 唤醒"]
    LF["生命周期：连接 invalidate/suspend 与引用计数"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（封送后经 XPC/Mach 通道）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-05｜NSXPCConnection｜消息形态：协议方法调用（OOP 契约）｜范式：结构化"]
```

#### G-M-L1-06｜CFMessagePort / NSMachPort / NSPort｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=Mach port 封装与 PortMessage；拷贝次数=2 次；阻塞/唤醒点=RunLoop / delegate 唤醒；权限检查点=port right 与名字注册权限；生命周期=端口与权利引用计数回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["轻量本地消息端口"]
  end
  subgraph S1["L1 接口层"]
    A["发送方"]
    B["接收方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：端口名字（CFMessagePort 名或 Mach port）"]
    CK["权限检查点：port right 与名字注册权限"]
    KO["内核对象：Mach port 封装与 PortMessage"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：端口消息队列"]
    WK["阻塞/唤醒点：RunLoop / delegate 唤醒"]
    LF["生命周期：端口与权利引用计数回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-06｜CFMessagePort / NSMachPort / NSPort｜消息形态：结构化消息｜范式：结构化"]
```

#### G-M-L1-07｜Distributed Objects / NSConnection｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=NSConnection 与端口名注册；拷贝次数=2 次（经 Mach 消息）；阻塞/唤醒点=同步远程消息等待；权限检查点=名字服务注册权限（无强身份校验）；生命周期=连接失效与对象释放

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["遗留对象化远程消息"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["NSDistantObject 提供方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：NSMachBootstrapServer 名字服务"]
    CK["权限检查点：名字服务注册权限（无强身份校验）"]
    KO["内核对象：NSConnection 与端口名注册"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：远程调用消息队列"]
    WK["阻塞/唤醒点：同步远程消息等待"]
    LF["生命周期：连接失效与对象释放"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（经 Mach 消息）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-07｜Distributed Objects / NSConnection｜消息形态：对象化远程消息（遗留）｜范式：结构化"]
```

#### G-M-L1-08｜分布式通知 / Apple Events / Pasteboard｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=通知中心、AEDesc、粘贴板服务；拷贝次数=2 次；阻塞/唤醒点=RunLoop 回调与事件递送唤醒；权限检查点=沙箱与 Apple Events 授权（TCC）；生命周期=随会话与应用生命周期

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["GUI 广播、脚本化与数据中转"]
  end
  subgraph S1["L1 接口层"]
    A["发送应用"]
    B["接收应用"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：通知名 / Apple Event 类与 ID / 粘贴板类型"]
    CK["权限检查点：沙箱与 Apple Events 授权（TCC）"]
    KO["内核对象：通知中心、AEDesc、粘贴板服务"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：事件/通知队列"]
    WK["阻塞/唤醒点：RunLoop 回调与事件递送唤醒"]
    LF["生命周期：随会话与应用生命周期"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-08｜分布式通知 / Apple Events / Pasteboard｜消息形态：高层结构化事件｜范式：结构化"]
```

#### G-M-L1-09｜BSD-POSIX 继承栈 / kqueue｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=fd 表、socket 与 kqueue；拷贝次数=2 次；共享映射 0 次；阻塞/唤醒点=kevent 阻塞与 EVFILT 唤醒；权限检查点=路径权限位、uid/gid 与沙箱；生命周期=fd 引用计数归零回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["跨 UNIX 兼容与事件监听"]
  end
  subgraph S1["L1 接口层"]
    A["POSIX 进程 A"]
    B["POSIX 进程 B"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：fd / FIFO 路径 / AF_UNIX 路径"]
    CK["权限检查点：路径权限位、uid/gid 与沙箱"]
    KO["内核对象：fd 表、socket 与 kqueue"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：内核缓冲与 kqueue 事件队列"]
    WK["阻塞/唤醒点：kevent 阻塞与 EVFILT 唤醒"]
    LF["生命周期：fd 引用计数归零回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次；共享映射 0 次"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-09｜BSD-POSIX 继承栈 / kqueue｜消息形态：字节流/数据报/事件｜范式：结构化"]
```

#### G-M-L1-10｜App Sandbox / mach-lookup｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=MACF 策略钩子与 port right；拷贝次数=仅控制信息；阻塞/唤醒点=被拒请求返回错误而非阻塞；权限检查点=mach-lookup 规则 / entitlement / 代码签名；生命周期=随进程与沙箱扩展

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["沙箱内的 IPC 端点可见性"]
  end
  subgraph S1["L1 接口层"]
    A["沙箱进程"]
    B["具名服务"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：Mach service 名经 launchd 查询"]
    CK["权限检查点：mach-lookup 规则 / entitlement / 代码签名"]
    KO["内核对象：MACF 策略钩子与 port right"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：无独立队列；检查发生在家门口"]
    WK["阻塞/唤醒点：被拒请求返回错误而非阻塞"]
    LF["生命周期：随进程与沙箱扩展"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：仅控制信息"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-M-L1-10｜App Sandbox / mach-lookup｜消息形态：查询/拒绝事务｜范式：结构化"]
```

### L2 消息队列图

#### G-M-L2-01｜Mach port 消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=ipc_port + ipc_space + ipc_kmsg；拷贝次数=2 次；OOL 走 vm_map_copy/COW；阻塞/唤醒点=mach_msg 收发阻塞与超时；权限检查点=port right 能力域（send/receive）；生命周期=权利引用计数归零转 dead name

```dot
digraph G_M_L2_01 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-M-L2-01｜Mach port 消息队列｜范式：结构化｜拷贝次数：2 次；OOL 走 vm_map_copy/COW｜生命周期：权利引用计数归零转 dead name";
  subgraph cluster_perm {
    label="权限域/命名空间：port right 能力域（send/receive）"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：ipc_port + ipc_space + ipc_kmsg"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 norm|msg#51|状态:待收}"];
    q1 [label="{槽位1|优先级层 norm|msg#52|状态:待收}"];
    q2 [label="{槽位2|优先级层 ool|msg#53|状态:线外}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nport right 能力域（send/receive）"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：qlimit / MACH_PORT_QLIMIT_*"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：mach_msg 收发阻塞与超时"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  TaskA [shape=box,style=filled,fillcolor="#dbe9ff",label="TaskA\n(生产者)"];
  TaskB [shape=box,style=filled,fillcolor="#dbe9ff",label="TaskB\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  TaskC [shape=box,style=filled,fillcolor="#dff5df",label="TaskC\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  TaskA -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  TaskB -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> TaskC [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-M-L2-02｜XPC 连接消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=xpc_connection_t + reply 队列；拷贝次数=2 次；xpc_shmem 共享映射；阻塞/唤醒点=异步 handler 与 invalidation 唤醒；权限检查点=代码签名要求/entitlement + launchd 命名空间；生命周期=launchd 托管 + 连接引用计数

```dot
digraph G_M_L2_02 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-M-L2-02｜XPC 连接消息队列｜范式：结构化｜拷贝次数：2 次；xpc_shmem 共享映射｜生命周期：launchd 托管 + 连接引用计数";
  subgraph cluster_perm {
    label="权限域/命名空间：代码签名要求/entitlement + launchd 命名空间"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：xpc_connection_t + reply 队列"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 msg|msg#61|状态:待派发}"];
    q1 [label="{槽位1|优先级层 reply|msg#62|状态:待回复}"];
    q2 [label="{槽位2|优先级层 err|msg#63|状态:失效}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\n代码签名要求/entitlement + launchd 命名空间"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：连接消息队列与屏障消息"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：异步 handler 与 invalidation 唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  Client [shape=box,style=filled,fillcolor="#dbe9ff",label="Client\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Listener [shape=box,style=filled,fillcolor="#dff5df",label="Listener\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  Client -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> Listener [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-M-L2-03｜CFMessagePort 消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=CFMessagePort 封装的 Mach port；拷贝次数=2 次；阻塞/唤醒点=RunLoop/delegate 唤醒；权限检查点=端口名注册权限 + port right；生命周期=port right 与 CF 对象释放

```dot
digraph G_M_L2_03 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-M-L2-03｜CFMessagePort 消息队列｜范式：结构化｜拷贝次数：2 次｜生命周期：port right 与 CF 对象释放";
  subgraph cluster_perm {
    label="权限域/命名空间：端口名注册权限 + port right"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：CFMessagePort 封装的 Mach port"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 ctx|msg#71|状态:待回调}"];
    q1 [label="{槽位1|优先级层 ctx|msg#72|状态:待回调}"];
    q2 [label="{槽位2|优先级层 ctx|msg#73|状态:已满}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\n端口名注册权限 + port right"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：Mach port qlimit"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：RunLoop/delegate 唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  Sender1 [shape=box,style=filled,fillcolor="#dbe9ff",label="Sender1\n(生产者)"];
  Sender2 [shape=box,style=filled,fillcolor="#dbe9ff",label="Sender2\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Receiver [shape=box,style=filled,fillcolor="#dff5df",label="Receiver\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  Sender1 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  Sender2 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> Receiver [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

### L3 内核层

#### G-M-L3-01｜Mach port / ipc_space 权利引用计数｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=ipc_port / ipc_space / ipc_entry / 消息队列；拷贝次数=2 次（OOL 走 vm_map_copy 页映射）；阻塞/唤醒点=等待队列与完成通知；权限检查点=持有 send right 即能力；生命周期=权利引用计数归零、port 销毁转 dead name

```mermaid
stateDiagram-v2
  direction LR
  [*] --> PortCreated : mach_port_allocate 建 ipc_port + 消息队列
  PortCreated --> ReceiveRight : 唯一 receive right 插入 ipc_space
  ReceiveRight --> SendRights : make-send / 消息内传递 send right
  SendRights --> DeadName : receive right 释放，权利转 dead name
  DeadName --> Destroyed : 全部权利引用计数归零
  Destroyed --> [*]
  note right of PortCreated
    图 G-M-L3-01｜Mach port / ipc_space 权利引用计数
    内核对象：ipc_port / ipc_space / ipc_entry / 消息队列
    拷贝次数：2 次（OOL 走 vm_map_copy 页映射）
    权限检查点：持有 send right 即能力
    生命周期：权利引用计数归零、port 销毁
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-M-L3-02｜mach_msg 内联/OOL 拷贝路径｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：内联/OOL/COW 拷贝路径与页映射层次需 cluster/record；按 11.3 第 1、5 行切 Graphviz

关键标注要素：内核对象=ipc_kmsg + vm_map_copy + 端口消息队列；拷贝次数=2 次（OOL 为页映射/COW）；阻塞/唤醒点=队列空/满等待；权限检查点=send right 校验；生命周期=消息与权利引用计数

```dot
digraph G_M_L3_02 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-M-L3-02｜mach_msg 内联/OOL 拷贝路径｜范式：结构化";
  subgraph cluster_kmsg { label="内核对象：ipc_kmsg + 端口消息队列"; color="#36c";
    node [shape=record];
    h [label="{Mach 消息头|msgh_bits/msgh_size|port rights}"];
    inl [label="{内联数据|拷贝1 用户→内核|拷贝2 内核→用户}"];
    ool [label="{线外 OOL 描述符|vm_map_copy / COW|页映射而非完整拷贝}"];
    q [label="{ipc_port 消息队列|qlimit 有界}"];
  }
  subgraph cluster_ctrl { label="标注要素"; style=dashed; color="#c33";
    ck [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：send right 校验（持有即能力）"];
    bp [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：队列空/满等待与 MACH_RCV_TIMED_OUT"];
    lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：消息与权利引用计数归零转 dead name"];
  }
  h -> inl -> q; h -> ool -> q; ck -> h; q -> bp; q -> lf;
}
```

#### G-M-L3-03｜launchd 引导命名空间树与按需启动｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：引导命名空间分层树需 cluster/rank 精确控制；按 11.3 第 5 行切 Graphviz

关键标注要素：内核对象=bootstrap port + launchd 注册表 + 服务进程；拷贝次数=仅控制信息；阻塞/唤醒点=客户端等待按需启动；权限检查点=命名空间归属 + mach-lookup；生命周期=launchd 托管空闲回收/崩溃重启

```dot
digraph G_M_L3_03 {
  rankdir=TB; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-M-L3-03｜launchd 引导命名空间树与按需启动｜范式：结构化";
  subgraph cluster_tree { label="命名空间树（内核对象：bootstrap port + launchd 注册表）"; color="#36c";
    node [shape=record];
    g [label="{全局/系统引导命名空间|LaunchDaemon / MachServices}"];
    u [label="{每用户命名空间|LaunchAgent}"];
    s [label="{每会话命名空间|服务名→send right 映射}"];
    p [label="{服务进程|空闲回收/崩溃重启}"];
  }
  g -> u -> s -> p;
  ck [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：命名空间归属 + mach-lookup(MACF/entitlement)"];
  bp [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：客户端等待按需启动完成"];
  lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：launchd 托管，按需启动/空闲回收/崩溃重启；拷贝次数：仅控制信息"];
  ck -> s; s -> bp; p -> lf;
}
```

#### G-M-L3-04｜MACF / 沙箱 mach-lookup 检查点｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=MACF hook / SBPL 规则 / port right；拷贝次数=仅控制信息；阻塞/唤醒点=被拒请求返回错误而非阻塞；权限检查点=MACF 策略 + 代码签名/entitlement；生命周期=随沙箱扩展与进程生命周期

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Lookup : 进程按 Mach service 名查询 launchd
  Lookup --> MACFHook : MACF policy hook 拦截 mach-lookup
  MACFHook --> Granted : 命中 entitlement/SBPL 规则→返回 send right
  MACFHook --> Denied : 拒绝→返回错误(不阻塞队列)
  Granted --> [*]
  Denied --> [*]
  note right of Lookup
    图 G-M-L3-04｜MACF / 沙箱 mach-lookup 检查点
    内核对象：MACF hook / SBPL 规则 / port right
    拷贝次数：仅控制信息
    权限检查点：MACF 策略 + 代码签名/entitlement
    生命周期：随沙箱扩展与进程生命周期
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

### 导航图

#### G-M-NAV-01｜macOS IPC 机制分层总览｜语法 `mermaid`｜范式 `结构化`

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
  NOTE["图 G-M-NAV-01｜macOS IPC 机制分层总览｜范式：结构化｜5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期"]
```

## 本档图预算表（逐行登记节选）

| 图编号 | 层/类别 | 机制族/内容 | 语法 | 切换理由 | 范式 | 关键标注要素 |
|---|---|---|---|---|---|---|
| G-M-L1-01 | L1 主流程图 | Mach port / rights / mach_msg | mermaid | — | 结构化 | 内核对象=ipc_port / ipc_space / 消息队列；拷贝次数=2 次；OOL 走 vm_map_copy 页映射；阻塞/唤醒点=mach_msg 收发阻塞与 MACH_RCV_TIMED_OUT；权限检查点=持有 send right 即能力；无独立 ACL；生命周期=权利引用计数归零、port 销毁转 dead name |
| G-M-L1-02 | L1 主流程图 | bootstrap / launchd | mermaid | — | 结构化 | 内核对象=bootstrap port 与 launchd 注册表；拷贝次数=仅控制信息；阻塞/唤醒点=按需启动期间客户端阻塞等待；权限检查点=launchd 引导命名空间与 mach-lookup 沙箱；生命周期=launchd 托管：空闲回收、崩溃重启 |
| G-M-L1-03 | L1 主流程图 | MIG | mermaid | — | 结构化 | 内核对象=mach_msg 消息与参数块；拷贝次数=2 次；大参数走 OOL；阻塞/唤醒点=同步 RPC 等待回复消息；权限检查点=port right 与消息描述符检查；生命周期=随 port right 与消息生命周期 |
| G-M-L1-04 | L1 主流程图 | XPC（C API） | mermaid | — | 结构化 | 内核对象=xpc_connection_t / xpc_object_t 字典；拷贝次数=2 次；xpc_shmem 走共享映射；阻塞/唤醒点=异步 handler 与连接失效通知；权限检查点=代码签名要求、entitlement 与沙箱 mach-lookup；生命周期=launchd 托管 + 连接引用计数 |
| G-M-L1-05 | L1 主流程图 | NSXPCConnection | mermaid | — | 结构化 | 内核对象=NSXPCInterface 与远程对象代理；拷贝次数=2 次（封送后经 XPC/Mach 通道）；阻塞/唤醒点=异步代理与错误 handler 唤醒；权限检查点=setCodeSigningRequirement（13.0+）与 entitlement；生命周期=连接 invalidate/suspend 与引用计数 |
| G-M-L1-06 | L1 主流程图 | CFMessagePort / NSMachPort / NSPort | mermaid | — | 结构化 | 内核对象=Mach port 封装与 PortMessage；拷贝次数=2 次；阻塞/唤醒点=RunLoop / delegate 唤醒；权限检查点=port right 与名字注册权限；生命周期=端口与权利引用计数回收 |
| G-M-L1-07 | L1 主流程图 | Distributed Objects / NSConnection | mermaid | — | 结构化 | 内核对象=NSConnection 与端口名注册；拷贝次数=2 次（经 Mach 消息）；阻塞/唤醒点=同步远程消息等待；权限检查点=名字服务注册权限（无强身份校验）；生命周期=连接失效与对象释放 |
| G-M-L1-08 | L1 主流程图 | 分布式通知 / Apple Events / Pasteboard | mermaid | — | 结构化 | 内核对象=通知中心、AEDesc、粘贴板服务；拷贝次数=2 次；阻塞/唤醒点=RunLoop 回调与事件递送唤醒；权限检查点=沙箱与 Apple Events 授权（TCC）；生命周期=随会话与应用生命周期 |
| G-M-L1-09 | L1 主流程图 | BSD-POSIX 继承栈 / kqueue | mermaid | — | 结构化 | 内核对象=fd 表、socket 与 kqueue；拷贝次数=2 次；共享映射 0 次；阻塞/唤醒点=kevent 阻塞与 EVFILT 唤醒；权限检查点=路径权限位、uid/gid 与沙箱；生命周期=fd 引用计数归零回收 |
| G-M-L1-10 | L1 主流程图 | App Sandbox / mach-lookup | mermaid | — | 结构化 | 内核对象=MACF 策略钩子与 port right；拷贝次数=仅控制信息；阻塞/唤醒点=被拒请求返回错误而非阻塞；权限检查点=mach-lookup 规则 / entitlement / 代码签名；生命周期=随进程与沙箱扩展 |
| G-M-L2-01 | L2 消息队列图 | Mach port 消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=ipc_port + ipc_space + ipc_kmsg；拷贝次数=2 次；OOL 走 vm_map_copy/COW；阻塞/唤醒点=mach_msg 收发阻塞与超时；权限检查点=port right 能力域（send/receive）；生命周期=权利引用计数归零转 dead name |
| G-M-L2-02 | L2 消息队列图 | XPC 连接消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=xpc_connection_t + reply 队列；拷贝次数=2 次；xpc_shmem 共享映射；阻塞/唤醒点=异步 handler 与 invalidation 唤醒；权限检查点=代码签名要求/entitlement + launchd 命名空间；生命周期=launchd 托管 + 连接引用计数 |
| G-M-L2-03 | L2 消息队列图 | CFMessagePort 消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=CFMessagePort 封装的 Mach port；拷贝次数=2 次；阻塞/唤醒点=RunLoop/delegate 唤醒；权限检查点=端口名注册权限 + port right；生命周期=port right 与 CF 对象释放 |
| G-M-L3-01 | L3 内核层 | Mach port / ipc_space 权利引用计数 | mermaid | — | 结构化 | 内核对象=ipc_port / ipc_space / ipc_entry / 消息队列；拷贝次数=2 次（OOL 走 vm_map_copy 页映射）；阻塞/唤醒点=等待队列与完成通知；权限检查点=持有 send right 即能力；生命周期=权利引用计数归零、port 销毁转 dead name |
| G-M-L3-02 | L3 内核层 | mach_msg 内联/OOL 拷贝路径 | dot | 内联/OOL/COW 拷贝路径与页映射层次需 cluster/record；按 11.3 第 1、5 行切 Graphviz | 结构化 | 内核对象=ipc_kmsg + vm_map_copy + 端口消息队列；拷贝次数=2 次（OOL 为页映射/COW）；阻塞/唤醒点=队列空/满等待；权限检查点=send right 校验；生命周期=消息与权利引用计数 |
| G-M-L3-03 | L3 内核层 | launchd 引导命名空间树与按需启动 | dot | 引导命名空间分层树需 cluster/rank 精确控制；按 11.3 第 5 行切 Graphviz | 结构化 | 内核对象=bootstrap port + launchd 注册表 + 服务进程；拷贝次数=仅控制信息；阻塞/唤醒点=客户端等待按需启动；权限检查点=命名空间归属 + mach-lookup；生命周期=launchd 托管空闲回收/崩溃重启 |
| G-M-L3-04 | L3 内核层 | MACF / 沙箱 mach-lookup 检查点 | mermaid | — | 结构化 | 内核对象=MACF hook / SBPL 规则 / port right；拷贝次数=仅控制信息；阻塞/唤醒点=被拒请求返回错误而非阻塞；权限检查点=MACF 策略 + 代码签名/entitlement；生命周期=随沙箱扩展与进程生命周期 |
| G-M-NAV-01 | 导航图 | macOS IPC 机制分层总览 | mermaid | — | 结构化 | 导航：分层模型 5 要素标注位置 |

---

## 本档大纲偏差核验摘要

> 完整登记见《三大系统IPC原理对比专题报告.md》§0；本档相关条目已就地修正。

| 编号 | 位置 | 修正要点 |
|---|---|---|
| 1 | 0.2/8.2 | 版本轴终点由 27.2.1 改为官方支持页当前最新 **27.3.1**，并补各版本最新补丁号 |
| 4 | 9-⑤ / 8.2 | 删去「Ventura 13 起」整体化表述，改为 12.0(C)→13.0(ObjC)→14.4(轻量)→26.0(requirement 对象) 四级时间线 |
| 10/11/12 | 12.2.2 | HT201260 仍有效但跳转 109033；Mach Overview 改 `developer.apple.com` 规范域名；XPC 现代文档为权威入口 |
| 19 | 13.3.1 | Mach Port Right、Audit Token、Code Signing Requirement、MACF、OOL、Thread Migration、Bootstrap Namespace 等条目简介修正 |


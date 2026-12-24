---
文档性质：正式调研报告分档（按《三大系统IPC机制调研计划.md》第 14 章拆分）
时间基准：2026-12-22（Asia/Shanghai）
数据截至：2026-12-22
对应骨架章节：2.x / 8.1 / 8.5 Windows 部分 / 9 乙型第 1、2、3 条 / 11 图预算 Windows 档
口径摘要版本：v1.0（正式调研核验后修订）
术语表指针：`IPC术语中英文对照表.md`（138 条，唯一术语锚点）
规范定义位置：`三大系统IPC原理对比专题报告.md`（L0~L3、12+6 维、打分口径、范式决策、图形语法、证据分级、官方 URL 全表）
---

# Windows 进程间通信（IPC）机制调研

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

> 本文件是后续加工用的正式调研正文，不是交付报告。所有「截止今日/最新版本/支持情况」以 2026-12-22（Asia/Shanghai）为界。
> 证据分级：S=官方规范/官方文档/Windows 版本信息页；A=官方实现与发布物（SDK 行为、Insider 构建、二进制与发布说明）；B=Microsoft Tech Community 等官方社区；C=学术/经典著作（仅旁证）。第三方博客、问答站、AI 生成内容不作为结论依据。

---

## 0. 摘要与口径

Windows 的 IPC 不是一张平铺的机制清单，而是一座四层栈：L0 场景层（用户看到的「剪贴板/拖放/DDE 会话/服务调用」）、L1 接口层（Win32、COM、Winsock、.NET 封装）、L2 系统抽象层（命名对象、管道文件系统、ALPC 端口、窗口站与桌面、AppContainer 隔离域）、L3 内核实现层（对象管理器、句柄表、Section、IoCompletionPort、ALPC 端口对象与消息队列）。同一段业务语义在不同层可能由完全不同的内核路径承载——例如「RPC 本地调用」在 L1 是 `Rpc*`，在 L2 是 `ncalrpc` 协议序列，在 L3 落到 ALPC 端口对象与内核消息队列；「共享内存」在 L1 是 `CreateFileMapping`/`MapViewOfFile`，在 L3 是 Section 对象加物理页映射。因此本正文对每个机制都按固定字段铺开，并明确拷贝次数、阻塞唤醒点、权限检查点与生命周期归属。

三条最重要的结论：其一，Windows IPC 的主干正在收敛到「ALPC 为本地内核通道、命名管道/COM/RPC 为上层契约、共享内存为大数据旁路」，而 Remote Mailslots、Network DDE、NetBIOS 数据报广播等 LAN Manager 遗产被系统性关闭（Win11 Insider Build 25314 起 Remote Mailslots 默认禁用，Server 2025 页写的是「已弃用」而非「不再支持」）[1][5]。其二，AppContainer 自 Windows 8 起不是「另一种权限」，而是独立命名对象命名空间 + 能力约束 + 回环限制三件套，导致传统 IPC 在 UWP 下必须靠 ACL、能力或显式豁免才能工作[2][3]。其三，大纲中若干断言与官方现行口径不符，最典型的是把 26H1 与 26H2 混为同一条就地更新轴、把 Remote Mailslots 的「已弃用」写成「不再支持」，以及三条引用 URL 的错误或迁移（详见第 8 章「大纲偏差与修正建议」）。

---

## 1. 分层模型：L0–L3 的定义与对应物

**L0 场景层**回答「用户或应用为什么要通信」：剪切/粘贴、拖放、OLE 嵌入、命令行管道重定向、服务与客户端请求应答、跨进程大数据交换、同一产品多进程协同、沙盒应用与全信任助手通信。**L1 接口层**是应用实际调用的 API 面：`OpenClipboard`/`SetClipboardData`、`SendMessage`/`WM_COPYDATA`、DDEML、`CreateNamedPipe`/`CreateFile`、Winsock、RPC Runtime、COM、.NET `System.IO.Pipes`/`MemoryMappedFiles`。**L2 系统抽象层**是可命名的、可授权的、跨进程可见的抽象：命名对象命名空间（`\\.\pipe\`、`\\.\mailslot\`、全局/会话/私有命名空间）、窗口站与桌面、Session 与 `Global\`/`Local\` 前缀、AppContainer 隔离命名空间、RPC 协议序列与终结点映射器、COM AppID/CLSID 注册。**L3 内核实现层**是对象与队列：对象管理器目录、句柄表、Section、端口对象、完成端口、ALPC 消息队列、令牌与完整性级别。

| 层 | 关注物 | 典型条目 | 跨进程可见性 |
|---|---|---|---|
| L0 | 场景 | 剪贴板、拖放、DDE 会话、服务调用 | 用户语义 |
| L1 | API | Win32 IPC、Winsock、RPC、COM、.NET | 进程内调用面 |
| L2 | 命名/权限抽象 | 命名对象、窗口站/桌面、Session、协议序列、AppID | 命名 + ACL |
| L3 | 内核对象与队列 | 对象管理器、句柄表、Section、ALPC 端口、IOCP | 句柄 + 内核引用 |

**L3 归一化视角**：无论 L1 用什么 API，最终都归到少数几种内核交互原语——(a) 句柄上的读写（管道、mailslot、文件、套接字）；(b) 映射视图后的内存访问（Section）；(c) 端口消息发送与等待（ALPC）；(d) 窗口消息投递（线程消息队列）；(e) 完成包投递（IOCP）；(f) 注册表/文件的持久化读写加变更通知。理解这一点后，「IPC 方式很多」只是接口层的表象，内核路径只有六条。

---

## 2. 核心机制逐个走完 L3

### 2.1 剪贴板（Clipboard）

| 字段 | 内容 |
|---|---|
| API 范式与形态 | `OpenClipboard`/`EmptyClipboard`/`SetClipboardData`/`GetClipboardData`/`CloseClipboard`；延迟渲染（`SetClipboardData(hMem=NULL)` + `WM_RENDERFORMAT`/`WM_RENDERALLFORMATS`）；剪贴板查看器链 `SetClipboardViewer`/`AddClipboardFormatListener` |
| 命名与发现 | 无全局命名；以「剪贴板格式」为类型键（标准格式 `CF_TEXT`/`CF_UNICODETEXT`/`CF_BITMAP` 与 `RegisterClipboardFormat` 注册的私有格式）；发现靠窗口句柄与格式枚举 `EnumClipboardFormats` |
| 数据类型与消息边界 | 以全局内存对象（`GMEM_MOVEABLE`）为载体，一次一个格式；本质是「一次性快照」而非流，无消息边界概念但有格式边界 |
| 生命周期 | 系统持有剪贴板内容；调用 `SetClipboardData` 时所有权移交系统，应用不得再写/释放（响应 `WM_RENDERFORMAT` 时例外，此时不得先 `OpenClipboard`）[16]；剪贴板所有者窗口关闭或他人 `EmptyClipboard` 时结束，所有者收到 `WM_DESTROYCLIPBOARD` |
| 实际应用 | 官方明示：用户命令驱动的剪切/复制/粘贴、OLE 拖放数据载体；DDE 的数据格式与剪贴板相同，DDE 可视为剪贴板机制的扩展[6] |
| 端点与内核对象抽象 | 端点=剪贴板所有者窗口（`HWND`）；内核侧为 win32k 的剪贴板状态与共享内存对象 |
| 命名空间/权限域 | 桌面（Desktop）与窗口站（Window Station）隔离；会话隔离意味着服务（Session 0）与用户桌面剪贴板不互通 |
| 权限检查点 | 打开剪贴板时的桌面访问权限；跨会话/跨桌面默认不通；完整性级别较低的进程无法向高完整性窗口粘贴内容 |
| 内核对象与数据结构 | 全局内存对象 + 剪贴板格式表 + 所有者窗口引用；延迟渲染时是「格式已声明、数据未物化」 |
| 拷贝/映射路径 | 粘贴时数据由全局内存映射到请求方（`GetClipboardData` 返回可锁定的句柄），通常 1 次映射 + 应用自行复制 |
| 阻塞唤醒点与等待队列 | `OpenClipboard` 在他人持有时阻塞（可超时）；查看器链通过窗口消息异步通知 |
| 状态迁移与故障模式 | 空 → 已打开 → 已填充 → 已关闭；典型故障：忘记 `CloseClipboard` 导致他人饥饿、延迟渲染窗口已销毁、跨桌面不可见 |

优缺点：优点是与用户操作天然契合、格式协商成熟、系统托管生命周期；缺点是完全同步于桌面会话、无跨会话能力、无流式语义、容量与性能不适合大数据。实现复杂度低，维护成本低（系统托管）。可观测性：窗口消息层面可追踪，剪贴板内容本身不易审计。身份校验强度弱（以桌面/窗口为界，不做调用方身份鉴别），攻击面是剪贴板投毒与剪贴板监听。适用：用户显式发起的短数据交换。

### 2.2 数据复制（WM_COPYDATA）与 DDE / NetDDE

**WM_COPYDATA** 是「用一个窗口消息捎带一块数据」：发送方 `SendMessage(hwnd, WM_COPYDATA, (WPARAM)hwnd, (LPARAM)&COPYDATASTRUCT)`，接收方在消息处理期间可读数据，但不得释放 `lParam` 所指内存，若需留用必须自行复制到本地缓冲区；数据内不得包含接收方无权访问的对象指针[7]。它是同步的：`SendMessage` 跨线程/跨进程时会阻塞发送线程直到接收方处理完毕，等价于「一次带内存的跨进程函数调用」。

**DDE（Dynamic Data Exchange）** 用三层命名（应用程序名、主题名、项目名）建立会话，底层由窗口消息 + 共享内存 + Atom 承载，数据格式与剪贴板一致[6]。DDE 会话在两个窗口之间进行，每个参与应用各持一个窗口。官方明示：DDE 效率不如新技术，仅在其它 IPC 机制不适用或必须与只支持 DDE 的既有应用对接时使用[6]。

| 字段 | WM_COPYDATA | DDE |
|---|---|---|
| API 范式 | `SendMessage` + `COPYDATASTRUCT` | DDEML（`DdeInitialize`/`DdeConnect`/`DdeClientTransaction`）或消息级 DDE |
| 命名发现 | 目标 `HWND`（需自己解决发现） | 服务名 + 主题名，广播 `WM_DDE_INITIATE` |
| 消息边界 | 单次消息，大小受限于实现 | 事务型（请求/建议/数据/执行） |
| 生命周期 | 消息处理期间有效 | 会话（Conversation）持续到一方终止 |
| 官方推荐度 | 可用，不推荐新协议 | 效率低，仅兼容既有应用[6] |
| 复杂度/维护 | 极低/低 | 中/高（状态机复杂） |

**甲型（范围外遗产，三句话制）**：Network DDE 由 Nddeapi.dll 提供，Windows Vista 起「不再支持」，该 DLL 仍存在但所有函数调用均返回 `NDDE_NOT_IMPLEMENTED`[4]；NetBIOS 数据报相关广播（含 `\\MAILSLOT\\LANMAN`、`\\MAILSLOT\\BROWSE` 的浏览器协议流量）依附 SMB1/NetBIOS 传输，随 SMB1 默认关闭而事实不可用；两者均不深入、不绘图。

### 2.3 文件映射（共享内存）

| 字段 | 内容 |
|---|---|
| API 范式与形态 | `CreateFileMapping`/`OpenFileMapping` + `MapViewOfFile`/`UnmapViewOfFile`；页文件支持的命名共享内存（`hFile=INVALID_HANDLE_VALUE`）或具名文件支持 |
| 命名与发现 | 命名对象，前缀语义：`Global\`（跨会话；创建全局 Section/file-mapping、符号链接等对象需 `SeCreateGlobalPrivilege`，打开仍受对象 DACL 限制）、`Local\`（会话私有）、私有命名空间（AppContainer）；管道式 `\\.\pipe\LOCAL\` 语法不可与内核对象前缀混淆[3] |
| 数据类型与消息边界 | 无类型、无边界：一段可寻址字节数组，协议完全由应用定义 |
| 生命周期 | Section 对象存在到最后句柄关闭；视图映射随进程或 `UnmapViewOfFile`；页文件内容不持久（页文件支持时进程退出即丢） |
| 实际应用 | 官方明示：同机多进程高效共享大量数据，须自行同步[6][3]；合理推断（需验证）：图形/音视频缓冲区、大型只读查找表 |
| 端点与内核对象抽象 | Section 对象 + 各进程地址空间中的视图（View） |
| 权限域 | SD/DACL + 完整性级别；跨会话可用 `Global\`（创建全局 Section/file-mapping、符号链接等对象需 `SeCreateGlobalPrivilege`，打开/映射仍受对象 DACL 限制）；AppContainer 需显式 ACL 授予其派生 SID |
| 权限检查点 | `OpenFileMapping` 时的 `SeAccessCheck`；`MapViewOfFile` 的页保护（`PAGE_READWRITE`/`PAGE_READONLY`/`PAGE_WRITECOPY`） |
| 内核对象与数据结构 | Section 对象、原型 PTE、物理页（或文件段）、控制区域（Control Area） |
| 拷贝路径 | 0 次拷贝：映射后双方直接读写同一物理页；这是相对管道/RPC 的核心优势 |
| 阻塞唤醒点 | 映射本身通常不阻塞；同步靠独立对象（Event/Mutex/Semaphore），等待在那些对象上，不在 Section 上 |
| 状态迁移与故障模式 | 创建 → 映射 → 读/写 → 解映射 → 句柄关闭回收；故障：无同步导致撕裂读写、长度/偏移校验缺失导致越界、一方映射为只读却写、跨会话名前缀写错 |

优缺点：优点是零拷贝、容量大、延迟低；缺点是不带消息语义与同步，必须自建协议、自建版本与生命周期协调，且「一方写坏全盘皆输」。实现复杂度中，维护成本中高（协议演进成本）。可观测性差（内容需自己打点）。身份校验强度取决于 ACL 设置质量；攻击面包括跨完整性级别读写、未校验长度引发的越界。适用：大块数据、只读共享、需低延迟的单向广播式数据面；不建议用它传小消息。

### 2.4 Mailslots / Remote Mailslots

| 字段 | 内容 |
|---|---|
| API 范式 | `CreateMailslot`/`GetMailslotInfo`/`SetMailslotInfo`；客户端 `CreateFile("\\\\.\\mailslot\\name")` + `WriteFile` |
| 命名发现 | `\\.\mailslot\`<name>；远程 `\\<host>\mailslot\`<name>；域广播 `\\<domain>\mailslot\`<name> |
| 数据类型与边界 | 面向消息：写入即一条消息，读取按消息；域广播消息 ≤ 400 字节（跨机 ≤ 424 字节），单点消息上限由创建时指定的最大消息大小决定 |
| 生命周期 | 本地对象：所有句柄关闭即删除 mailslot 及其内容；不可创建远程 mailslot，只能写 |
| 实际应用 | 官方明示：发送/接收短消息、域内广播；官方文档同时建议改用命名管道或 Winsock[5] |
| 伪文件与队列抽象 | Mailslot 伪文件（由 mailslot 文件系统实现，以文件句柄/File 对象访问）+ 内存消息队列 |
| 权限域 | 命名对象 SD/DACL；远程路径受 SMB 会话与共享访问控制约束 |
| 拷贝路径 | 本地：写入 → 内核缓冲 → 读取，2 次拷贝；远程：SMB_COM_TRANSACTION 封装为 NetBIOS 数据报，经由 SMB1/CIFS 浏览器协议路径 |
| 阻塞唤醒点 | `ReadFile` 在无消息时阻塞，可带超时 |
| 故障模式 | 无投递保证、无确认、无顺序保证；广播不可靠；Remote Mailslots 依赖 SMB1，已默认禁用 |

可观测性：ETW/SMB 日志可看到事务；身份校验强度弱（远程侧几乎不提供强身份）；维护成本高（协议面持续收缩）。适用场景收敛为：本地极简单向通知（仍建议改用事件或管道），远程场景应视为不可用。

### 2.5 匿名管道与命名管道

| 字段 | 匿名管道 | 命名管道 |
|---|---|---|
| API 范式 | `CreatePipe` | `CreateNamedPipe`/`ConnectNamedPipe`/`CreateFile` 或 `CallNamedPipe` |
| 单向/双工 | 单向；双工需两条 | 单向或全双工 |
| 命名发现 | 无名，靠句柄继承 | `\\.\pipe\`<name>；实例共享名称，各自独立缓冲与句柄 |
| 消息边界 | 字节流 | 字节流或消息模式（`PIPE_TYPE_MESSAGE`） |
| 网络 | 不可跨网络、不可用于无关进程 | 可跨网络（SMB）；仅本地用应拒绝 `NT AUTHORITY\NETWORK`[29] 或改用本地 RPC |
| 生命周期 | 两端句柄关闭即回收 | 服务端创建实例、客户端连接；实例数上限，服务端循环 `ConnectNamedPipe` |
| 身份/模拟 | 无 | 支持客户端模拟（`ImpersonateNamedPipeClient`） |
| 拷贝路径 | 2 次（用户↔内核缓冲） | 同左；远程经 SMB 重定向器再走网络栈 |
| 阻塞唤醒点 | `ReadFile`/`WriteFile`；重叠 I/O + IOCP 可异步 | 同左，另有 `ConnectNamedPipe` 等待连接、`WaitNamedPipe` |
| 状态迁移 | 创建→读写→两端关闭 | 创建实例→监听→连接→读写→断开→实例回收 |

命名管道的定位是「本地请求/应答与流式的默认选择」：全信任端点不需要包标识或 `\\.\pipe\LOCAL\` 前缀[3]。优点：面向流或消息、可模拟客户端、有 ACL、跨机可用、与文件 API 一致。缺点：需要自己定义帧格式，远程暴露受 SMB 与防火墙策略影响，实例与线程池管理有成本。可观测性好（句柄、ETW、SMB 会话均可观测）。身份校验强度中（ACL + 模拟令牌），攻击面是命名管道劫持与跨会话名称碰撞（应配合 `Global\`/`Local\` 与 DACL 收紧）。

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 1：ALPC 三端口对象与内核消息队列（拷贝 1 次；唤醒点为消息入队/完成端口；权限检查点为 SD/DACL 与完整性级别；生命周期随端口句柄与连接）。数据来源：Microsoft Learn（ALPC ETW 类、ncalrpc、RPC 接口限制）[8][9][10]*

### 2.6 MSRPC / LRPC / LPC / ALPC

这是 Windows 本地 IPC 的「主干道」，也是大纲中最需要修正术语的一节。

**LPC（Local Procedure Call）** 是 NT 早期的本地端口机制；**LRPC** 是在 LPC 之上的优化形态；**ALPC（Advanced Local Procedure Call）** 是 Vista/Server 2008 起的内部通道，ETW 的 ALPC 类从 Windows Vista 与 Windows Server 2008 起可用，事件类型覆盖发送、接收、等待回复、等待新消息、停止等待[8]。公开稳定的编程面不是 `NtAlpc*`（ntdll 私有），而是 **RPC Runtime**：本地调用走 `ncalrpc` 协议序列，`endpoint("ncalrpc:[port-name]")`，端口名 ≤ 53 字符、不含反斜杠、不带计算机名[9]。RPC 支持三类协议：NCACN（面向连接）、NCADG（数据报）、NCALRPC（本地）[11]。官方建议：仅本机接收的服务器用 `ncalrpc`，接受远程调用用 `ncacn_ip_tcp`[12]。

| 字段 | 内容 |
|---|---|
| API 范式 | MIDL 生成代理/存根；`RpcServerUseProtseq`/`RpcServerRegisterIf`/`RpcServerRegisterAuthInfo`/`RpcBindingInqAuthClient` |
| 命名发现 | `ncalrpc:[port]` 或终结点映射器（`RpcEpRegister`）；远程经 `ncacn_ip_tcp`/`ncacn_np` |
| 数据类型 | IDL 强类型；NDR 序列化；支持 [in]/[out]/[unique]/[ptr] 等 |
| 生命周期 | 服务端注册接口并监听；客户端绑定→调用→释放；端口对象与连接随句柄引用计数 |
| 内核对象抽象 | ALPC 连接端口（命名、可 ACL）、客户端通信端口、服务端通信端口；消息队列与完成列表 |
| 权限检查点 | 端口对象 SD/DACL；`RestrictRemoteClients`（GPO：无限制/仅已验证/不经身份验证例外）[10]；安全回调 `RPC_IF_ALLOW_*`；`ncacn_np` 不受该限制约束（向后兼容）[10] |
| 拷贝路径 | 小消息经端口消息复制（约 1 次用户→内核，再内核→接收方）；大块用段（Section）传递避免复制 |
| 阻塞唤醒点 | 原理层（内部/未公开稳定 ABI，仅 L3 说明，应用应使用 RPC Runtime `ncalrpc`）：`NtAlpcSendWaitReceivePort` 发送并等待回复；等待新消息；`AlpcUnwait` 取消等待；可关联 IOCP 完成 |
| 故障模式 | 服务端崩溃导致连接中断、超时、版本不匹配（`RPC_S_UNKNOWN_IF`）、权限不足、端点未注册 |

优缺点：强类型 + 版本化 + 鉴权 + 位置透明，是系统级与产品级 IPC 的首选；代价是 IDL 维护、存根部署、错误码面大。实现复杂度高，维护成本中（契约演进需守兼容规则）。可观测性极好（ETW ALPC 类、RPC 内部事件）。身份校验强度高（认证级别、安全回调、ACL），攻击面是未认证匿名调用与接口暴露（应配 `RestrictRemoteClients` 与接口 ACL）。适用：跨进程结构化调用、系统服务接口、需要强契约的场景。

### 2.7 COM / DCOM / 进程外 COM

COM 本地服务器（LocalServer，即进程外 COM）是「以对象为单位的 RPC」：CLSID 定位实现、AppID 承载安全配置、代理/存根跨进程序列化。安全模型分激活安全（能否启动服务器）与调用安全（能否调用对象），支持 Kerberos、Schannel、委托级模拟、 AppID 上的认证级别与 Cloaking[13]。启动权限与访问权限可以不同（例如仅管理员可启动，交互用户可调用）[14]。提权 Moniker（`Elevation:Administrator!new:{clsid}`）是典型的跨完整性边界激活路径，`BIND_OPTS3` 自 Vista 引入[15]。

| 字段 | 内容 |
|---|---|
| API 范式 | `CoCreateInstance`/`CoGetObject`/`CoInitializeSecurity`；`IClientSecurity`/`IServerSecurity` |
| 命名发现 | CLSID + AppID（注册表或包清单）；Moniker（`new:`、`Elevation:`、`session:` 等）；DCOM 经 ORPC |
| 类型系统 | IDL/类型库，强类型、引用计数、Apartment 模型 |
| 生命周期 | 引用计数 + 类工厂；服务器可由 SCM 拉起；进程外服务器需自己管理退出条件 |
| 权限检查点 | 激活权限、访问权限、认证级别、模拟级别、完整性级别（提权 Moniker 走 UAC） |
| 拷贝路径 | 参数经 RPC 通道复制；大对象可用 `IMemory`/共享内存或文件映射旁路 |
| 故障模式 | 注册缺失、位数不匹配（32/64 位代理存根）、Apartment 死锁、版本不兼容、激活被拒 |

优点：强契约 + 生命周期自动化 + 与脚本/自动化生态兼容；缺点：注册与部署复杂、Apartment 与线程模型陡峭、跨版本兼容负担重。维护成本中高。适用：需要对象语义、组件复用、跨进程激活；官方推荐度：仍是支持的桌面 IPC 路径，新代码常以 WinRT/AppService 或 RPC 替代。

### 2.8 窗口消息与会话/桌面隔离

`SendMessage` 同步、`PostMessage` 异步；跨进程传数据用 `WM_COPYDATA`（见 2.2）。窗口消息的范围由窗口站与桌面界定：服务在 Session 0，交互式用户在 Session 1+，跨会话窗口消息不可达。Session 0 隔离白皮书明确：跨 Session 通信应使用命名管道、WCF 等 IPC 而非窗口消息；共享对象可用 DACL 约束，跨 Session 的内核对象以 `Global\` 命名[17]。优点：与 UI 天然集成、极轻量；缺点：仅限同一桌面/会话、同步调用易死锁（发送线程阻塞在接收方消息循环）、无法跨会话。可观测性一般（窗口消息可挂钩），身份校验弱（以桌面为界），攻击面是 `SendMessage` 跨完整性级别投递与 Shatter 类攻击。

### 2.9 Winsock（TCP/UDP、AF_INET、回环）与 AF_UNIX

| 字段 | 内容 |
|---|---|
| API 范式 | `socket`/`bind`/`listen`/`accept`/`connect`/`send`/`recv`；Winsock 2 可选择把套接字句柄当文件句柄用 |
| 命名发现 | 地址：IPv4/IPv6 端口；回环 127.0.0.1 / ::1；AF_UNIX：路径名（Win32 UTF-8 路径）、抽象、无名 |
| 类型与边界 | 字节流（TCP/SOCK_STREAM）或数据报（UDP）；AF_UNIX 目前仅 SOCK_STREAM |
| 生命周期 | 监听套接字 → 接受 → 连接关闭；`shutdown` 提供半关闭语义（命名管道无直接等价物） |
| 内核对象抽象 | 套接字对象 + 传输提供者（AF_UNIX 由 `afunix.sys` 实现，绑定文件为 NTFS 重解析点） |
| 权限域 | 回环不是认证：其他本地进程也可连接[3]；AF_UNIX 用文件路径权限控制 |
| 拷贝路径 | 用户缓冲 → 内核 socket 缓冲 → 对端，通常 2 次；回环路径短 |
| 阻塞唤醒点 | `accept`/`connect`/`recv`/`send` 阻塞，或经 `WSAEventSelect`、IOCP 异步 |
| 故障模式 | 端口占用、连接重置、半开连接、回环被 AppContainer 网络隔离阻断 |

AF_UNIX 自 Windows 10 Insider Build 17063 起引入，用于同机 Win32 进程 IPC，主打跨平台移植便利；不支持 `SOCK_DGRAM`/`SOCK_SEQPACKET`、不支持 `SCM_RIGHTS`/`SCM_CREDENTIALS` 辅助数据、不支持 autobind、`socketpair` 不在 Winsock 2.0 中[18]。适用：需要 BSD 套接字语义或跨平台复用代码的本地 IPC；不适合作为强身份边界。

### 2.10 App Services 与 AppContainer 约束

App Service 是 UWP/包标识应用之间的注册式服务：提供者需在清单声明 app-service，WinUI 3 提供者用进程外后台任务；消费者与提供者都需要包标识[3]。它本质是「包清单注册 + 代理激活 + 底层 broker/ALPC 通道」，对应用呈现为 `AppServiceConnection` 消息收发。

AppContainer 的三重约束（Windows 8 起）：(1) 独立命名对象命名空间——默认只能访问自己创建的命名对象，与全信任进程的全局命名空间隔离；要与打包应用共享命名对象，创建时必须在 ACL 中授予其包系列名派生的 SID，打开时需限定名称[2]；(2) 能力（Capability）约束——网络访问受能力声明限制；(3) 回环限制——IP 回环地址不能用于两个不同应用之间的 IPC，仅同一应用内允许；`CheckNetIsolation.exe LoopbackExempt` 仅为开发/诊断豁免，非生产策略[19]。UWP 对 UWP 的回环需 `LoopbackAccessRules` 且仅支持 TCP，不支持 UDP[3]。

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 2：AppContainer 独立命名对象命名空间 + 回环受限 + ACL 授权路径（权限检查点：SD/DACL + 完整性级别；生命周期随包激活与连接）。数据来源：Microsoft Learn（共享命名对象、AppContainer 隔离、网络隔离回环）[2][3][19]*

### 2.11 文件系统与注册表交换

**文件系统**作为 IPC：约定路径 + 文件锁/共享模式 + 目录变更通知（`ReadDirectoryChangesW`）。优点：简单、可审计、可恢复、支持大数据；缺点：延迟高、需要自建原子性与通知、受文件系统与重定向（WOW64、MSIX 虚拟化）影响。可观测性最好。适用：非实时、需持久或需人工可查的交换。

**注册表**作为 IPC：`RegCreateKeyEx`/`RegSetValueEx` + `RegNotifyChangeKeyValue`。官方口径明确：注册表适合存少量配置数据，跨进程共享状态应考虑命名共享内存、命名管道或文件，「注册表没有内建的变更通知机制、只有粗粒度通知」；IPC 主题页直接写明「通常不建议在 IPC 中使用注册表，现有代码仍支持」[20][3][28]。打包应用受注册表虚拟化影响，写入被重定向到包私有配置单元，这会使跨包可见性与预期不符[3]。身份校验：键的 SD/DACL；攻击面：跨完整性写入、虚拟化导致的可见性错配。

### 2.12 IOCP 作为完成通知通道

IOCP 本身不是独立的 IPC 传输，而是异步完成的分发机制：句柄（管道、套接字、mailslot、文件）与完成端口关联，完成包入队，工作线程 `GetQueuedCompletionStatus` 取出。`PostQueuedCompletionStatus` 可向完成端口投递一个自定义完成包，系统不使用也不校验这三个值，`lpOverlapped` 甚至不需要指向真实 `OVERLAPPED`——这使它可作为「跨进程轻量通知」使用[21]。ALPC 端口也可关联完成端口与完成列表。优点：与 I/O 统一、高并发友好；缺点：需要共享完成端口句柄（通常靠继承或 `DuplicateHandle`），本身不携带数据语义。适用：同源多进程的 I/O 与通知统一调度。

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 3：命名管道/ALPC 的用户态↔内核 2 次拷贝 vs 文件映射的 0 次拷贝映射路径（权限检查点在打开/映射时；阻塞点在读/写与等待）。数据来源：Microsoft Learn（管道、文件映射、WM_COPYDATA、AF_UNIX）[6][7][18]*

---

## 3. 机制总表：优缺点、复杂度、推荐度与弃用状态

| 机制 | 优点 | 缺点 | 实现复杂度 | 维护成本 | 可观测性 | 身份校验强度 | 官方推荐度/状态（截至 2026-12-22） |
|---|---|---|---|---|---|---|---|
| 剪贴板 | 与用户操作契合、系统托管 | 仅桌面会话、无流语义 | 低 | 低 | 中 | 弱 | 原生支持 |
| WM_COPYDATA | 极简、同步 | 无发现机制、易死锁 | 低 | 低 | 中 | 弱 | 原生支持（仅限 UI 场景） |
| DDE | 与剪贴板格式一致、事务型 | 效率低、状态机复杂 | 中 | 高 | 中 | 弱 | 不再推荐，仅兼容既有应用[6] |
| Network DDE | — | Vista 起返回 NDDE_NOT_IMPLEMENTED | — | — | — | — | 已移除或不可用[4] |
| 文件映射（共享内存） | 0 拷贝、大容量 | 无同步、无消息语义 | 中 | 中高 | 差 | 取决于 ACL | 原生支持（大数据首选）[3] |
| Mailslot（本地） | 极简单向 | 不可靠、无确认 | 低 | 中 | 中 | 弱 | 可用但建议改用管道/Winsock[5] |
| Remote Mailslots | — | 依赖 SMB1、不安全 | — | 高 | 中 | 弱 | 已弃用（Win11 25314 起默认禁用）[1] |
| 匿名管道 | 简单、继承即用 | 仅亲缘进程、单向 | 低 | 低 | 好 | 无 | 原生支持 |
| 命名管道 | 全双工、可模拟、可 ACL | 需自定义帧、远程受 SMB 约束 | 中 | 中 | 好 | 中 | 原生支持（本地请求/应答首选）[3] |
| RPC（ncalrpc） | 强类型、鉴权、版本化 | IDL 与存根维护 | 高 | 中 | 极好 | 高 | 原生支持（系统级首选）[9][10] |
| COM/进程外 COM | 对象语义、激活自动化 | 注册/Apartment 负担 | 高 | 中高 | 好 | 高 | 原生支持 |
| 窗口消息 | 与 UI 集成、轻量 | 不跨会话/桌面 | 低 | 低 | 中 | 弱 | 原生支持（禁用于服务通信）[17] |
| Winsock（TCP/UDP/回环） | 跨平台、协议通用 | 回环非认证、需自建帧 | 中 | 中 | 好 | 低 | 原生支持 |
| AF_UNIX | BSD 语义、跨平台移植 | 仅 SOCK_STREAM、无辅助数据 | 中 | 中 | 中 | 中（文件权限） | 原生支持（Win10 17063+）[18] |
| App Services | 包内集成、清单驱动 | 需包标识、仅限包场景 | 中 | 中 | 中 | 中高 | 原生支持（UWP/打包应用）[3] |
| 文件系统 | 可审计、可恢复 | 延迟高、需自建通知 | 低 | 中 | 极好 | 取决于 ACL | 原生支持 |
| 注册表 | 兼容旧代码 | 无内建变更通知、虚拟化 | 低 | 中 | 好 | 取决于 ACL | 不建议用于新 IPC 协议[3][20] |
| IOCP 完成通知 | 与 I/O 统一、高并发 | 无数据语义、需共享句柄 | 中 | 中 | 好 | 取决于句柄 ACL | 原生支持（作为通知旁路）[21] |

---

## 4. 版本支持矩阵（Windows 7 → Windows 11 26H2）

四类支持状态：●原生支持 / ◐受限或需额外授权 / ◌已弃用或不再推荐 / ○已移除或不可用。

| 机制 | Win7 / 2008R2 | Win8 / 2012 | Win8.1 / 2012R2 | Win10 / 2016-2019 | Win11 21H2-24H2 / 2022-2025 | Win11 25H2 | Win11 26H1（新设备轴） | Win11 26H2 |
|---|---|---|---|---|---|---|---|---|
| 剪贴板/WM_COPYDATA | ● | ● | ● | ● | ● | ● | ● | ● |
| DDE（本地） | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ |
| Network DDE | ○ | ○[4] | ○ | ○ | ○ | ○ | ○ | ○ |
| 文件映射 | ● | ●（AppContainer 隔离起） | ● | ● | ● | ● | ● | ● |
| Mailslot 本地 | ● | ● | ● | ● | ● | ● | ● | ● |
| Remote Mailslots | ◐ | ◐ | ◐ | ◐（SMB1 默认禁用） | ◌（25314 起默认禁用）[1] | ◌（Server 2025 页：已弃用）[22] | ◌（Server 2025 页：已弃用）[22] | ◌（Server 2025 页：已弃用）[22] |
| 匿名/命名管道 | ● | ● | ● | ● | ● | ● | ● | ● |
| RPC / ALPC | ● | ● | ● | ● | ● | ● | ● | ● |
| COM/进程外 COM | ● | ● | ● | ● | ● | ● | ● | ● |
| 窗口消息 | ● | ● | ● | ● | ● | ● | ● | ● |
| Winsock 回环 | ● | ●（回环隔离起） | ● | ● | ● | ● | ● | ● |
| AF_UNIX | ○ | ○ | ○ | ◐（17063 Insider 起）[18] | ● | ● | ● | ● |
| App Services / AppContainer | ○ | ●（Win8 引入）[2] | ● | ● | ● | ● | ● | ● |
| 注册表 IPC | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ | ◌ |

> 列轴说明：`Win11 25H2` 与 `Win11 26H2` 属于就地更新轴（24H2 → 25H2 → 26H2，共享服务分支、启用包交付）；`Win11 26H1（新设备轴）` 是面向 2026 年初新上市设备的并行轴，不作为 24H2/25H2 现有设备的就地更新。

**版本轴锚点（必须显式说明）**：Windows 11 版本信息页列出现行版本与上市日期——26H2 于 2026-09-29 进入正式发布频道（当前最新 26300.10253，2026-12-11）[24]；26H1 于 2026-02-10 上市（28000.3784），官方明确「26H1 旨在为 2026 年初开始陆续上市的新设备提供支持，并非面向现有设备的功能更新，不作为现有设备上 24H2 或 25H2 的就地更新提供」[24]；25H2 2025-09-30、24H2 2024-10-01（家庭/专业版更新终止）[24]。26H2 与 25H2/24H2 共享服务分支与代码库，以启用包方式交付[25]。因此「版本轴」应画成两条：就地更新轴 24H2 → 25H2 → 26H2，与新设备轴 26H1（并行、不合流）。

**证据标注约定**：表中「●/◐」为官方文档明示（S 级）；「Remote Mailslots 在 Win11 25314 起默认禁用」为官方发布物明示（B 级 + A 级）；「Server 2025」页措辞为「远程 Mailslot 已弃用」（S 级）[22]；AF_UNIX 的 SOCK_DGRAM 等未支持项为官方博客明示（A 级）[18]；「26H2 之后版本状态」为待验证/未确认，不作结论。

---

## 5. 乙型深入事件

### 事件一：Remote Mailslots 的退场

**时间线**：源自 LAN Manager DOS 时代（早于 Windows NT）→ Windows 2000/XP 作为「第二类 mailslot」无连接广播广泛使用（浏览器服务、NET SEND）→ SMB1 自 Windows 10 起默认禁用 → 2023-03-08 官方博客宣布：Windows 11 Insider Preview Build 25314 与 Windows Server Preview Build 25314 起默认禁用 Remote Mailslots，错误码 3025 `ERROR_REMOTE_MAILSLOTS_DEPRECATED`，可用 `Set-SmbClientConfiguration -EnableMailslots $true` 临时恢复 → Windows Server 2025 页写明「远程 Mailslot 已弃用」，并预告「最终可能被移除，会像 SMB1 那样给出充分公开警告」[1][22]。

**官方原话与理由**：「Remote Mailslots will get officially deprecated in the next release of Windows and Windows Server, meaning that it can eventually be removed altogether.」理由：协议不安全、不可靠、几十年前就已被更好的技术取代，「should not be used under any circumstances」[1]。Server 2025 页的措辞是「远程 Mailslot 已弃用……是一种过时的简单 IPC 方法，不可靠也不安全」[22]。

**技术根因**：传输依赖 NetBIOS 数据报，报文封装为 `SMB_COM_TRANSACTION` 经 SMB1/CIFS 浏览器协议发送（`\\MAILSLOT\\LANMAN`、`\\MAILSLOT\\BROWSE`）；无连接、无投递保证、无顺序与确认；域广播 ≤ 400/424 字节；随 SMB1 退役而失去承载。

**替代方案**：本地用命名管道、ALPC/RPC 或事件对象；跨机用命名管道（SMB 之上）、RPC over `ncacn_ip_tcp`、Winsock 或消息队列；服务发现用 DNS/AD 而非浏览器广播。

**存量系统风险**：仍依赖 `NET SEND`、浏览器服务通告、老旧资产管理/杀毒/工业软件的域广播发现逻辑，在启用 SMB1 的前提下会开始收到 3025 错误；临时重开 `EnableMailslots` 只是拖延，且重开 SMB1 的代价远高于收益。

### 事件二：注册表作为「新 IPC 协议」的否定

**时间线**：注册表自 NT 起即被当作轻量共享存储 → 打包应用引入注册表虚拟化（写入重定向到包私有配置单元）→ 官方文档明确区分「配置存储」与「IPC」，指出注册表不适合作为共享状态通道。

**官方原话与理由**：IPC 主题页写「注册表：通常不建议在 IPC 中使用注册表，但现有代码仍支持这样的用法」[3]；注册表函数页写「共享状态：考虑命名共享内存、命名管道或文件——注册表没有内建的变更通知机制，只有粗粒度的 `RegNotifyChangeKeyValue`」[20]。

**技术根因**：写放大与持久化语义不匹配「消息」；变更通知是粗粒度、无顺序、可合并、无法表达「谁改的」；MSIX/AppContainer 虚拟化使写入落到私有视图，跨包不可见；键的 DACL 与完整性级别让跨完整性写入需刻意放宽。

**替代方案**：命名管道或 RPC 做请求/应答；共享内存 + 事件做大数据；文件 + 目录变更通知做可审计交换；`ApplicationData.LocalSettings`（UWP/WinUI）做配置。

**存量系统风险**：把 `RegNotifyChangeKeyValue` 当可靠信号量的旧代码会随机丢事件；在打包场景下「写注册表通知助手」会静默失效。

### 事件三：UWP/AppContainer 下传统 IPC 的约束

**时间线**：Windows 8 引入 AppContainer（进程隔离、窗口隔离、独立对象命名空间）[2] → Win8 起 IP 回环对 Windows Runtime 应用受限，`CheckNetIsolation.exe` 提供诊断豁免[19] → 后续版本强化：打包桌面全信任进程不继承这些限制，包标识 ≠ AppContainer 隔离[3]。

**官方原话与理由**：「Applications that run in an AppContainer (such as UWP apps) have an isolated named-object namespace by default — they can only access named objects they've created.」共享需创建时设 ACL 并用包系列名派生 SID[2]；「Network communication using an IP loopback address cannot be used for interprocess communication (between two different apps) in a Windows Runtime app since this is restricted by network isolation」[19]。

**技术根因**：AppContainer 令牌带 AppContainer SID 与能力 SID，对象管理器在解析命名对象时把 AppContainer 进程放入私有对象目录；回环由网络隔离策略在传输层拦截；命名管道需 `\\.\pipe\LOCAL\` 语法与匹配 ACL[2][3]。

**替代方案**：App Services（清单声明、双方需包标识）；对传统端点用 `DeriveAppContainerSidFromAppContainerName` + ACL 授予；全信任助手进程（`windows.fullTrustProcess`）做桥；RPC 终结点加 ACL 并将能力映射为自定义能力。

**存量系统风险**：把「包标识」误当「AppContainer」而预期 IPC 受阻（或反之），导致过度放宽 ACL；生产环境依赖 `CheckNetIsolation` 豁免；UDP 回环在 UWP 对 UWP 场景无 `LoopbackAccessRules` 支持。

---

## 6. L3 统一模型（纯结构化描述）

**对象管理器与句柄表**：命名对象位于对象管理器目录树（`\Device\NamedPipe`、`\BaseNamedObjects`、`\Sessions\<n>\...`）。进程句柄表把句柄值映射为对象体指针 + 授予访问掩码；`DuplicateHandle` 与句柄继承是跨进程传递能力的两种内核途径。命名解析顺序由设备映射与会话/私有命名空间决定，`Global\`/`Local\` 前缀显式选择会话全局或会话私有命名空间。

**安全描述符 / DACL / 完整性级别**：每个可命名对象带安全描述符（Owner、Group、DACL、SACL）。打开时执行访问检查：令牌 → 完整性级别校验（低完整性写入被拒）→ DACL ACE 逐条匹配 → 返回授予访问掩码。命名管道、文件映射、事件/互斥体、RPC 端口、注册表键都走同一检查路径；COM 在其上叠加激活/调用权限与认证级别。

**ALPC 端口对象与消息队列的统一模型**：连接端口（命名、可 ACL）用于接纳连接；每次连接由内核派生客户端通信端口与服务端通信端口；消息在这些端口的消息队列/消息区中流转，等待线程进入内核等待队列，可被完成端口或完成列表唤醒；`NtAlpcSendWaitReceivePort`（内部/未公开稳定 ABI，仅作 L3 原理说明；应用应使用 RPC Runtime `ncalrpc`）把发送与等待合并为一次系统调用。ETW 可见发送、接收、等待回复、等待新消息、停止等待五类事件[8]。

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

---

## 7. 可观测性、身份校验与攻击面小结

可观测性从好到差大致为：ETW（ALPC/RPC/文件/句柄）> 句柄与命名对象枚举 > 网络会话（SMB）> 窗口消息钩子 > 共享内存内容（需自打点）。身份校验强度分层：RPC 认证级别 + 安全回调 + 端口 ACL（高）> COM 激活/调用权限（高）> 命名管道 ACL + 模拟（中）> 文件映射/文件/注册表 ACL（取决于配置）> Winsock 回环与窗口消息（弱，回环不是认证[3]）。主要攻击面：命名对象劫持与前置 squatting、跨完整性级别写入、回环端口未授权监听、未认证 RPC 接口暴露（应设 `RestrictRemoteClients`[10]）、DDE 与 OLE 降级利用、剪贴板监听。缓解的共同做法是：显式 DACL（而非默认 DACL）、最小权限打开、避免 `Global\` 滥用、对 AppContainer 用派生 SID 精确授权、跨会话走 RPC/管道而非窗口消息。

---

## 8. 大纲偏差与修正建议（逐条核验）

格式：大纲位置与原文断言 → 实际核验结果（含官方 URL）→ 修正建议。

| # | 大纲位置与原文断言 | 实际核验结果 | 修正建议 |
|---|---|---|---|
| 1 | 0.2 / 版本轴：称 Windows 11 版本信息页列 26H2 于 2026-09-29 发布 | 版本信息页确实列 26H2 正式发布频道上市日期 2026-09-29、最新 26300.10253（2026-12-11）[24]；同页明确 26H1 上市 2026-02-10，且「旨在为 2026 年初起陆续上市的新设备提供支持，并非面向现有设备的功能更新，不作为现有设备 24H2/25H2 的就地更新」[24]。若大纲把 26H1 画进同一条就地更新轴，则与官方不符 | 版本轴拆两条：就地更新轴 24H2→25H2→26H2（共享服务分支、启用包交付[25]）；新设备轴 26H1（并行、不合流）。保留 26H2=2026-09-29 的断言，但补注「以启用包提供给 25H2/24H2 合格设备」 |
| 2 | 9 清单第 1 条：称 Windows Server 2025「不再支持」Remote Mailslots | Server 2025 页官方措辞为「远程 Mailslot 已弃用」（Remote Mailslot 已弃用；最初在 MS-DOS 引入，过时、不可靠、不安全；在 Win11 Insider 25314 中默认禁用）[22]。Tech Community 原文是「will get officially deprecated in the next release ... can eventually be removed altogether」，即先弃用、将来可能移除[1]。「不再支持」是过度表述 | 改为「已弃用（deprecated），Windows 11 Insider Build 25314 起默认禁用；未来版本可能移除，移除前会有公开警告」。不要写「不再支持/已移除」 |
| 3 | 12.2.1：URL `https://learn.microsoft.com/zh-hk/windows-server/get-started/removed-deprecated-features-windows-server-2019` | 该路径当前仍可访问（页面标题「已移除或不再在 Windows Server 中开发的功能」），但它已是不再绑定 Server 2019 的泛化页，实际现行内容落在 `removed-features-19?tabs=ws25`（含 WS2025/2022/2019/2016 分页）[22][23]。链接未失效但已非最佳锚点 | 主引用改为 `https://learn.microsoft.com/zh-cn/windows-server/get-started-19/removed-features-19?tabs=ws25`；旧 zh-hk 链接作为历史别名保留并标「已迁移/内容泛化」 |
| 4 | 12.2.1：URL `https://techcommunity.microsoft.com/t5/excel/excel/m-p/3762048` | 该 URL 指向 Tech Community 的 Excel 板块帖子，与 Remote Mailslots 无关（Excel 板块已并入 Microsoft 365 TC 并做重定向）[26]。真实文章为 `https://techcommunity.microsoft.com/blog/filecab/the-beginning-of-the-end-of-remote-mailslots-as-part-of-windows-insider/3762048`[1] | 替换为 filecab 博客真实 URL；删除 excel/m-p/3762048，避免把 Excel 社区内容当作 Mailslot 证据 |
| 5 | 12.2.1：URL `https://msdn.microsoft.com/zh-cn/library/aa365574.aspx` | 仍可访问并重定向到 Learn 的「进程间通信」总览页（现行内容含 AF_UNIX 说明）[6][27]。属于旧 MSDN 永久链接，可用但非规范 | 规范链接改为 `https://learn.microsoft.com/zh-cn/windows/win32/ipc/interprocess-communications`；旧链接标「重定向可用，非规范」 |
| 6 | 8.1 / 0.5 版本轴：需区分「官方文档明示」「官方发布物推定」「待验证」 | 版本信息页为 S 级（明示）；Insider 构建行为为 B 级 + A 级；Server 2025 页为 S 级；26H2 之后版本状态、AF_UNIX 未来支持 SOCK_DGRAM 等属「待验证/未确认」 | 在版本矩阵每格补证据等级与锚点；「待验证」项显式标注，不得当确证 |
| 7 | 13.3.1 术语表（Windows 相关条目）中文译名与简介 | 常见误译与混淆点：ALPC 应为「高级本地过程调用」（非「高级本地过程调用协议」）；LRPC/LPC 为「本地过程调用/轻量（优化）本地过程调用」，不应混作两个独立机制；ncalrpc 是「RPC 协议序列」而非独立 IPC；Mailslot 规范译名「邮件槽」（官方页面也写「mailslot/邮件槽」）；AppContainer 官方译「AppContainer 隔离」而非「应用容器」；Window Station/Desktop 应译「窗口站/桌面」；Section 应译「节/区段」而非「段」 | 术语表逐条对齐官方译名：ALPC=高级本地过程调用；LPC/LRPC=本地过程调用/优化本地过程调用；ncalrpc=本地 RPC 协议序列；Mailslot=邮件槽；AppContainer=AppContainer（隔离）；Window Station=窗口站；Desktop=桌面；Section=节（对象）。并在 ALPC 条目注明「非公开稳定编程面，稳定面为 RPC Runtime」 |

---

## 9. 引用来源（逐条标注核验状态与支撑结论）

[1] https://techcommunity.microsoft.com/blog/filecab/the-beginning-of-the-end-of-remote-mailslots-as-part-of-windows-insider/3762048 （B 级，已命中）
> “Starting with Windows 11 Insider Preview Build 25314, remote mailslot is disabled by default.” 支撑：Remote Mailslots 默认禁用与错误码 3025。

[2] https://learn.microsoft.com/en-in/windows/apps/develop/communication/sharing-named-objects （S 级，已命中）
> “Applications that run in an AppContainer (such as UWP apps) have an isolated named-object namespace by default — they can only access named objects they've created.” 支撑：AppContainer 命名对象隔离与 ACL 共享方式。

[3] https://learn.microsoft.com/en-nz/windows/apps/develop/communication/interprocess-communication （S 级，已命中，页面 2026-12-15 修订）
> “Registry … Not recommended for new IPC protocols” 与 “Loopback isn't authentication”。支撑：IPC 机制选择建议、注册表不推荐、回环非认证、AppContainer 附加限制。

[4] https://learn.microsoft.com/zh-tw/windows/win32/ipc/managing-dde-shares （S 级，已命中）
> “不再支持網路 DDE。Windows Vista 上存在 Nddeapi.dll，但所有函數呼叫都會傳回 NDDE_NOT_IMPLEMENTED。” 支撑：Network DDE 已移除可用实现。

[5] https://learn.microsoft.com/en-us/Windows/win32/ipc/mailslots （S 级，已命中）
> “You can choose to use named pipes or Windows Sockets instead of mailslots for interprocess communications.” 支撑：Mailslot 替代建议。

[6] https://learn.microsoft.com/en-us/windows/win32/ipc/interprocess-communications （S 级，已命中，2026-12-10 修订）
> “DDE is not as efficient as newer technologies. However, you can still use DDE if other IPC mechanisms are not suitable...” 支撑：DDE 效率与适用边界、剪贴板/DDE/文件映射/管道/RPC/Winsock 总览。

[7] https://learn.microsoft.com/en-us/windows/win32/dataxchg/wm-copydata （S 级，已命中）
> “接收應用程式不應釋放 lParam 引用的記憶體。” 支撑：WM_COPYDATA 生命周期约束。

[8] https://learn.microsoft.com/zh-cn/Windows/Win32/etw/alpc （S 级，已命中）
> “最低受支持的客户端 Windows Vista … 最低受支持的服务器 Windows Server 2008” 支撑：ALPC ETW 类与五类事件、支持起点。

[9] https://learn.microsoft.com/zh-cn/Windows/Win32/midl/ncalrpc （S 级，已命中）
> “ncalrpc 关键字将本地进程间通信标识为终结点的协议系列。” 支撑：ncalrpc 协议序列语义与端口名约束。

[10] https://learn.microsoft.com/en-us/windows-server/security/rpc-interface-restrict （S 级，已命中）
> “使用命名管道协议序列 (ncacn_np) 的 RPC 客户端不受本部分中讨论的所有限制影响。” 支撑：RestrictRemoteClients 与命名管道豁免。

[11] https://msdn.microsoft.com/ZH-CN/LIBRary/aa378665.aspx （S 级，已命中）
> “Microsoft RPC 支持三种 RPC 协议：NCACN、NCADG、NCALRPC。” 支撑：RPC 协议分类。

[12] https://learn.microsoft.com/zh-tw/Windows/win32/rpc/making-the-server-available-on-the-network （S 级，已命中）
> “預期在本機接收呼叫的伺服器應該使用 ncalrpc。” 支撑：本地服务器协议选择建议。

[13] https://learn.microsoft.com/en-nz/Windows/win32/com/security-in-com （S 级，已命中）
> “COM security relies on authentication … and authorization … activation security … call security.” 支撑：COM 安全模型。

[14] https://learn.microsoft.com/en-us/windows-hardware/drivers/image/out-of-process-com-objects-for-wia-drivers （S 级，已命中）
> “Launch permissions … Access permissions … do not have to match.” 支撑：COM 启动/访问权限分离。

[15] https://msdn.microsoft.com/zh-cn/library/windows/desktop/ms679687.aspx （S 级，已命中）
> “Elevation:Administrator!clsid:{guid}” 与 “BIND_OPTS3 is new in Windows Vista.” 支撑：提权 Moniker 与起点版本。

[16] https://msdn.microsoft.com/EN-US/library/ms649014 （S 级，已命中）
> “The window remains clipboard owner until it closes or another window empties the clipboard.” 支撑：剪贴板所有权与延迟渲染。

[17] https://technet.microsoft.com/zh-cn/library/ee663077(it-it).aspx （S 级，已命中）
> “可以使用命名管道或者其他的进程间通信(IPC)结构(除窗体消息之外)来跨Session通信。” 支撑：Session 0 隔离与跨会话 IPC 建议。

[18] https://devblogs.microsoft.com/commandline/af_unix-comes-to-windows/ （A 级，已命中）
> “Beginning in Insider Build 17063, you'll be able to use the unix socket (AF_UNIX) address family on Windows to communicate between Win32 processes.” 支撑：AF_UNIX 起点与未支持特性。

[19] https://msdn.microsoft.com/en-US/LIbrary/hh780593.aspx （S 级，已命中）
> “Network communication using an IP loopback address cannot be used for interprocess communication (between two different apps) in a Windows Runtime app.” 支撑：AppContainer 回环限制与 CheckNetIsolation 豁免性质。

[20] https://learn.microsoft.com/en-us/Windows/win32/sysinfo/registry-functions （S 级，已命中）
> “Shared state between processes … the registry has no change notification built into value reads.” 支撑：注册表不适合共享状态。

[21] https://learn.microsoft.com/zh-cn/Windows/Win32/fileio/postqueuedcompletionstatus （S 级，已命中）
> “系统不使用或验证这些值。具体而言，lpOverlapped 参数不需要指向 OVERLAPPED 结构。” 支撑：IOCP 作为自定义通知通道。

[22] https://learn.microsoft.com/zh-cn/windows-server/get-started-19/removed-features-19?tabs=ws25 （S 级，已命中）
> “远程 Mailslot 已弃用。远程 Mailslot 协议最初在 MS DOS 中引入，是一种过时的简单 IPC 方法，不可靠也不安全。” 支撑：Server 2025 措辞为「已弃用」。

[23] https://learn.microsoft.com/zh-hk/windows-server/get-started/removed-deprecated-features-windows-server-2019 （S 级，已命中；内容已泛化、非 2019 专属）
> “已停止開發的功能 … 我們不再積極開發這些功能，並可能從未來的更新中刪除它們。” 支撑：旧 URL 状态核验。

[24] https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information?culture=zh-cn&country=cn （S 级，已命中，2026-12-11 修订）
> “Windows 11 版本 26H1 旨在为从 2026 年初开始陆续上市的新设备提供支持，并非面向现有设备的功能更新。此版本不作为现有设备上 24H2 或 25H2 的就地更新提供。” 支撑：版本轴与 26H2=2026-09-29。

[25] https://blogs.windows.com/windowsexperience/2026/09/29/how-to-get-windows-11-2026-update/ （A 级，已命中）
> “Windows 11, version 26H2 is delivered as an enablement package for eligible devices running Windows 11, versions 25H2 and 24H2.” 支撑：26H2 交付形态。

[26] https://techcommunity.microsoft.com/t5/excel/excel/m-p/4241884 （B 级，已命中）
> “Excel TC joined Microsoft 365 TC. … direct linking to the Excel Blog and Forum will work as before.” 支撑：excel/m-p/3762048 为错误锚点的判断（该板块已合并重定向）。

[27] https://msdn.microsoft.com/zh-cn/library/aa365574.aspx （S 级，已命中；旧链接重定向可用）
> “从 Windows 预览体验成员内部版本 17063 开始,你可以使用 Windows 上的 unix 套接字 (AF_UNIX) 地址系列在 Win32 进程之间进行通信。” 支撑：旧 URL 重定向状态核验。

[28] https://learn.microsoft.com/zh-cn/windows/uwp/communication/interprocess-communication （S 级，已命中，2020-03-23）
> “通常不建议在 IPC 中使用注册表，但现有代码仍支持这样的用法。” 支撑：注册表 IPC 否定口径与打包应用命名管道 `\\.\pipe\LOCAL\` 语法。

[29] https://learn.microsoft.com/zh-cn/windows/win32/ipc/named-pipes （S 级，已命中）
> “如果伺服器服務正在執行，則所有命名管道都可從遠端訪問。如果您想要只在本機使用命名管道，請拒絕存取NT AUTHORITY\NETWORK。” 支撑：命名管道远程暴露与本地化收紧方式。

---

## 10. 待验证/未确认清单

1. Windows 11 26H2 之后的功能更新节奏与具体版本命名（27H1 等）——无官方页面，未确认。
2. AF_UNIX 未来是否支持 `SOCK_DGRAM`/`SOCK_SEQPACKET` 与 `SCM_RIGHTS`——官方称「可考虑」，无承诺[18]。
3. Remote Mailslots 的具体移除版本与时间——官方仅称「最终可能被移除，会有充分公开警告」，未给版本[1][22]。
4. 32/64 位混合场景下某些 IPC 句柄截断行为的现行细节——旧文档口径，需以当前 SDK 头与 WOW64 文档复核。
5. ALPC 端口对象内部结构体字段（非公开）——仅可由符号与逆向旁证，不作为结论依据。

---

*正文结束。所有 mermaid/dot/plantuml 图均为原理示意图，标注了内核对象、拷贝次数、阻塞/唤醒点、权限检查点、生命周期五要素。本正文不含程序代码。*

---

## 图组（本档 18 张，编号与关键标注要素）

> 单图标注 5 要素：内核对象、拷贝次数、阻塞/唤醒点、权限检查点、生命周期；跨语法同义规则见《三大系统IPC原理对比专题报告.md》§制图规范。

### L1 主流程图

#### G-W-L1-01｜剪贴板 / WM_COPYDATA / DDE｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=剪贴板全局区 / 窗口消息队列；拷贝次数=2 次（用户→内核→用户）；阻塞/唤醒点=SendMessage 阻塞与消息泵唤醒；权限检查点=窗口站/桌面与 UIPI 消息过滤；生命周期=随进程/会话，显式清空或关闭

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["GUI 数据交换与脚本化联动"]
  end
  subgraph S1["L1 接口层"]
    A["发送进程"]
    B["接收进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：窗口句柄/剪贴板格式、DDE 会话名"]
    CK["权限检查点：窗口站/桌面与 UIPI 消息过滤"]
    KO["内核对象：剪贴板全局区 / 窗口消息队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：窗口消息队列 / 剪贴板格式链表"]
    WK["阻塞/唤醒点：SendMessage 阻塞与消息泵唤醒"]
    LF["生命周期：随进程/会话，显式清空或关闭"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户→内核→用户）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-01｜剪贴板 / WM_COPYDATA / DDE｜消息形态：松散耦合消息/数据报｜范式：结构化"]
```

#### G-W-L1-02｜文件映射 Section｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=Section 对象 + 共享物理页；拷贝次数=0 次数据拷贝（缺页与映射成本另计）；阻塞/唤醒点=无内置阻塞，需另配事件/互斥体；权限检查点=创建时 DACL 与完整性级别；生命周期=handle 引用计数归零回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["大块数据共享"]
  end
  subgraph S1["L1 接口层"]
    A["映射进程 A"]
    B["映射进程 B"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：对象管理器目录名或继承句柄"]
    CK["权限检查点：创建时 DACL 与完整性级别"]
    KO["内核对象：Section 对象 + 共享物理页"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：页表映射，无内核队列"]
    WK["阻塞/唤醒点：无内置阻塞，需另配事件/互斥体"]
    LF["生命周期：handle 引用计数归零回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：0 次数据拷贝（缺页与映射成本另计）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-02｜文件映射 Section｜消息形态：共享区无消息边界｜范式：结构化"]
```

#### G-W-L1-03｜Mailslots / Remote Mailslots｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=Mailslot 伪文件（File 对象）+ 内存消息队列；拷贝次数=2 次（远程经 SMB1 事务封装）；阻塞/唤醒点=无送达确认；读端阻塞等待；权限检查点=SMB/NetBIOS 与 ACL（远程槽）；生命周期=服务器句柄关闭时队列销毁

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["域内广播与短消息"]
  end
  subgraph S1["L1 接口层"]
    A["写入方"]
    B["创建槽的接收方"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：\.\mailslot\<name> 与域广播名"]
    CK["权限检查点：SMB/NetBIOS 与 ACL（远程槽）"]
    KO["内核对象：Mailslot 伪文件（File 对象）+ 内存消息队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：定长数据报（域广播 ≤400B）"]
    WK["阻塞/唤醒点：无送达确认；读端阻塞等待"]
    LF["生命周期：服务器句柄关闭时队列销毁"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（远程经 SMB1 事务封装）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-03｜Mailslots / Remote Mailslots｜消息形态：数据报，保留边界、无确认｜范式：结构化"]
```

#### G-W-L1-04｜匿名 / 命名管道｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=管道文件系统对象与实例缓冲；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=读/写满时进入等待队列；权限检查点=CreateNamedPipe 的 DACL/模拟级别；生命周期=所有实例句柄关闭后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["本地请求响应与流式传输"]
  end
  subgraph S1["L1 接口层"]
    A["客户端"]
    B["管道服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：继承句柄或 \.\pipe\<name>"]
    CK["权限检查点：CreateNamedPipe 的 DACL/模拟级别"]
    KO["内核对象：管道文件系统对象与实例缓冲"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：有界字节流缓冲"]
    WK["阻塞/唤醒点：读/写满时进入等待队列"]
    LF["生命周期：所有实例句柄关闭后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户↔内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-04｜匿名 / 命名管道｜消息形态：字节流，无消息边界（消息模式可附加）｜范式：结构化"]
```

#### G-W-L1-05｜MSRPC / LRPC / LPC / ALPC｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=ALPC 连接端口与通信端口对象；拷贝次数=2 次；大块走 Section 视图 0 次；阻塞/唤醒点=NtAlpcSendWaitReceivePort 合并发送等待（内部/未公开稳定 ABI，仅 L3 原理说明，应用应使用 RPC Runtime `ncalrpc`）；权限检查点=端口 ACL、RPC 认证级别与安全回调；生命周期=端口与连接对象引用计数回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["本地与跨机过程调用"]
  end
  subgraph S1["L1 接口层"]
    A["RPC 客户端"]
    B["RPC 服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：协议序列 ncalrpc / endpoint mapper / ALPC port 名"]
    CK["权限检查点：端口 ACL、RPC 认证级别与安全回调"]
    KO["内核对象：ALPC 连接端口与通信端口对象"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：消息队列 / 消息区 / Section 视图"]
    WK["阻塞/唤醒点：NtAlpcSendWaitReceivePort 合并发送等待（内部/未公开稳定 ABI，仅 L3 原理说明；应用使用 ncalrpc）"]
    LF["生命周期：端口与连接对象引用计数回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次；大块走 Section 视图 0 次"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-05｜MSRPC / LRPC / LPC / ALPC｜消息形态：结构化事务消息｜范式：结构化"]
```

#### G-W-L1-06｜COM / DCOM / 进程外 COM｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=COM 对象与 RPC 通道（本机 LRPC/ALPC）；拷贝次数=2 次（本机经 RPC 通道）；阻塞/唤醒点=同步调用等待回复、异步回调唤醒；权限检查点=启动/访问 ACL 与认证级别；生命周期=AddRef/Release 引用计数与宿主托管

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["组件化对象调用"]
  end
  subgraph S1["L1 接口层"]
    A["COM 客户端"]
    B["COM 服务器 / 代理宿主"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：CLSID 与注册表激活、ROT"]
    CK["权限检查点：启动/访问 ACL 与认证级别"]
    KO["内核对象：COM 对象与 RPC 通道（本机 LRPC/ALPC）"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：封送后的调用缓冲"]
    WK["阻塞/唤醒点：同步调用等待回复、异步回调唤醒"]
    LF["生命周期：AddRef/Release 引用计数与宿主托管"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（本机经 RPC 通道）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-06｜COM / DCOM / 进程外 COM｜消息形态：事务式接口调用（OOP 契约）｜范式：结构化"]
```

#### G-W-L1-07｜窗口消息与会话隔离｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=线程消息队列与窗口对象；拷贝次数=2 次（WM_COPYDATA 另含内存拷贝）；阻塞/唤醒点=消息泵阻塞等待队列非空；权限检查点=UIPI 完整性级别与会话隔离；生命周期=随窗口/线程销毁

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["GUI 事件广播与通知"]
  end
  subgraph S1["L1 接口层"]
    A["发送线程"]
    B["窗口过程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：HWND / 窗口站与桌面"]
    CK["权限检查点：UIPI 完整性级别与会话隔离"]
    KO["内核对象：线程消息队列与窗口对象"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：投递/发送消息队列"]
    WK["阻塞/唤醒点：消息泵阻塞等待队列非空"]
    LF["生命周期：随窗口/线程销毁"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（WM_COPYDATA 另含内存拷贝）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-07｜窗口消息与会话隔离｜消息形态：结构化窗口消息｜范式：结构化"]
```

#### G-W-L1-08｜Winsock / AF_UNIX / 回环｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=socket 对象与接收/发送队列；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=阻塞 recv / IOCP 完成唤醒；权限检查点=回环隔离策略与 AppContainer 能力；生命周期=套接字关闭后引用计数回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["跨主机与本机网络通信"]
  end
  subgraph S1["L1 接口层"]
    A["套接字客户端"]
    B["套接字服务端"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：IP:port / 文件路径或抽象命名空间（AF_UNIX）"]
    CK["权限检查点：回环隔离策略与 AppContainer 能力"]
    KO["内核对象：socket 对象与接收/发送队列"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：有界发送/接收缓冲"]
    WK["阻塞/唤醒点：阻塞 recv / IOCP 完成唤醒"]
    LF["生命周期：套接字关闭后引用计数回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（用户↔内核）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-08｜Winsock / AF_UNIX / 回环｜消息形态：字节流或数据报｜范式：结构化"]
```

#### G-W-L1-09｜App Services / AppContainer｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=ValueSet 属性包与连接对象；拷贝次数=2 次（序列化后经内核通道）；阻塞/唤醒点=连接建立与请求响应等待；权限检查点=包标识、能力 SID 与独立命名对象命名空间；生命周期=连接关闭或宿主回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["打包应用间受控协作"]
  end
  subgraph S1["L1 接口层"]
    A["消费方应用"]
    B["提供方应用/后台任务"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：清单声明的 AppService 名与包标识"]
    CK["权限检查点：包标识、能力 SID 与独立命名对象命名空间"]
    KO["内核对象：ValueSet 属性包与连接对象"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：受约束的属性包通道"]
    WK["阻塞/唤醒点：连接建立与请求响应等待"]
    LF["生命周期：连接关闭或宿主回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（序列化后经内核通道）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-09｜App Services / AppContainer｜消息形态：基本类型属性包｜范式：结构化"]
```

#### G-W-L1-10｜文件系统 / 注册表交换｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=文件对象 / 注册表键与缓存；拷贝次数=2 次（经缓存/落盘）；阻塞/唤醒点=RegNotifyChangeKeyValue 粗粒度通知；权限检查点=文件 DACL、键 DACL 与虚拟化视图；生命周期=文件/键持久，需显式删除

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["非实时配置与状态交换"]
  end
  subgraph S1["L1 接口层"]
    A["写进程"]
    B["读进程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：文件路径 / 注册表键路径"]
    CK["权限检查点：文件 DACL、键 DACL 与虚拟化视图"]
    KO["内核对象：文件对象 / 注册表键与缓存"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：无队列，落盘或缓存"]
    WK["阻塞/唤醒点：RegNotifyChangeKeyValue 粗粒度通知"]
    LF["生命周期：文件/键持久，需显式删除"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（经缓存/落盘）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-10｜文件系统 / 注册表交换｜消息形态：无消息语义｜范式：结构化"]
```

#### G-W-L1-11｜IOCP 完成通知｜语法 `mermaid`｜范式 `结构化`

关键标注要素：内核对象=完成端口队列与关联句柄；拷贝次数=2 次（重叠 I/O 数据）；阻塞/唤醒点=线程在队列上阻塞并被唤醒；权限检查点=句柄打开时访问掩码；生命周期=关闭完成端口与所有关联句柄后回收

```mermaid
flowchart LR
  subgraph S0["L0 场景层"]
    SC["高并发异步完成汇聚"]
  end
  subgraph S1["L1 接口层"]
    A["提交方"]
    B["工作线程"]
  end
  subgraph S2["L2 系统抽象层"]
    NM["命名与发现：完成端口句柄与完成键"]
    CK["权限检查点：句柄打开时访问掩码"]
    KO["内核对象：完成端口队列与关联句柄"]
  end
  subgraph S3["L3 内核实现层"]
    Q["队列/缓冲：完成包 FIFO 队列"]
    WK["阻塞/唤醒点：线程在队列上阻塞并被唤醒"]
    LF["生命周期：关闭完成端口与所有关联句柄后回收"]
  end
  SC --> A --> NM --> CK --> KO --> Q
  Q -->|"拷贝次数：2 次（重叠 I/O 数据）"| WK --> B
  KO -.-> LF
  style CK fill:#ffe4e1,stroke:#c33
  style WK fill:#e6f0ff,stroke:#36c
  style LF fill:#e9f7e9,stroke:#393
  NOTE["图 G-W-L1-11｜IOCP 完成通知｜消息形态：完成通知条目｜范式：结构化"]
```

### L2 消息队列图

#### G-W-L2-01｜Mailslot 数据报队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=Mailslot 伪文件（File 对象）/服务器句柄 + 内存消息队列；拷贝次数=2 次（写入经内核拷贝）；阻塞/唤醒点=读端阻塞等待数据报；权限检查点=Mailslot 名与 SMB/NetBIOS 权限域；生命周期=服务器句柄关闭即销毁

```dot
digraph G_W_L2_01 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-W-L2-01｜Mailslot 数据报队列｜范式：结构化｜拷贝次数：2 次（写入经内核拷贝）｜生命周期：服务器句柄关闭即销毁";
  subgraph cluster_perm {
    label="权限域/命名空间：Mailslot 名与 SMB/NetBIOS 权限域"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：Mailslot 伪文件（File 对象）/服务器句柄 + 内存消息队列"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 0|msg#1|状态:待读}"];
    q1 [label="{槽位1|优先级层 0|msg#2|状态:待读}"];
    q2 [label="{槽位2|优先级层 0|msg#3|状态:已满}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\nMailslot 名与 SMB/NetBIOS 权限域"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：最大消息 400/424B 与队列上限"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：读端阻塞等待数据报"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  W1 [shape=box,style=filled,fillcolor="#dbe9ff",label="W1\n(生产者)"];
  W2 [shape=box,style=filled,fillcolor="#dbe9ff",label="W2\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  R1 [shape=box,style=filled,fillcolor="#dff5df",label="R1\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  W1 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  W2 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> R1 [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

#### G-W-L2-02｜ALPC 端口消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT

关键标注要素：内核对象=ALPC 连接端口/通信端口；拷贝次数=2 次；大块 Section 视图 0 次；阻塞/唤醒点=等待回复/等待新消息被唤醒；权限检查点=端口 ACL + RPC 认证级别；生命周期=端口引用计数归零回收

```dot
digraph G_W_L2_02 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-W-L2-02｜ALPC 端口消息队列｜范式：结构化｜拷贝次数：2 次；大块 Section 视图 0 次｜生命周期：端口引用计数归零回收";
  subgraph cluster_perm {
    label="权限域/命名空间：端口 ACL + RPC 认证级别"; style=dashed; color="#c33";
    subgraph cluster_q {
      label="内核对象：ALPC 连接端口/通信端口"; style=rounded; color="#36c";
      node [shape=record,fontname="WenQuanYi Micro Hei"];
    q0 [label="{槽位0|优先级层 高|msg#101|状态:待接收}"];
    q1 [label="{槽位1|优先级层 中|msg#102|状态:待接收}"];
    q2 [label="{槽位2|优先级层 低|msg#103|状态:排队}"];
      q0 -> q1 -> q2 [style=invis,constraint=true];
    }
    chk [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：入队前校验\n端口 ACL + RPC 认证级别"];
    bp [shape=box,style=filled,fillcolor="#fff3cd",label="背压阈值：消息队列与消息区配额"];
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：等待回复/等待新消息被唤醒"];
  }
  subgraph cluster_prod { label="生产者集合"; style=invis;
  Client1 [shape=box,style=filled,fillcolor="#dbe9ff",label="Client1\n(生产者)"];
  Client2 [shape=box,style=filled,fillcolor="#dbe9ff",label="Client2\n(生产者)"];
  }
  subgraph cluster_cons { label="消费者集合"; style=invis;
  Server [shape=box,style=filled,fillcolor="#dff5df",label="Server\n(消费者)"];
  }
  qlast [shape=point,width=0.01,label=""];
  Client1 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  Client2 -> q0 [label="入队(拷贝1)",ltail="cluster_prod"];
  qlast -> Server [label="出队(拷贝2)",lhead="cluster_cons"];
  chk -> q0 [style=dotted,label="检查通过"];
  bp -> wq [style=dashed,label="队列满→生产者入等待队列"];
  wq -> q0 [style=dashed,label="唤醒后重试入队"];
}
```

### L3 内核层

#### G-W-L3-01｜NT 对象管理器/句柄表/命名目录｜语法 `mermaid`｜范式 `结构化`

关键标注要素：对象管理器目录树与句柄表；拷贝次数=0（句柄复制）；权限检查点=SeAccessCheck+完整性级别；生命周期=引用计数归零；阻塞/唤醒点=无（命名解析同步）

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Idle
  Idle --> Open : 名字解析(BaseNamedObjects 目录或会话私有命名空间)
  Open --> Checked : 令牌→IL 校验→DACL ACE 匹配
  Checked --> HandedOut : 授予访问掩码写入句柄表
  HandedOut --> Closing : CloseHandle / DuplicateHandle 继承
  Closing --> Destroyed : 引用计数归零
  Destroyed --> [*]
  note right of Idle
    图 G-W-L3-01｜NT 对象管理器/句柄表/命名目录
    内核对象：对象管理器目录项/句柄表项
    拷贝次数：0 次（仅句柄与访问掩码）
    权限检查点：SeAccessCheck + 完整性级别
    生命周期：引用计数归零即回收
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-W-L3-02｜ALPC 端口对象与消息队列｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：内核对象与通信端口的严格层次需用 cluster/rank 表达；按 11.3 第 5 行切 Graphviz

关键标注要素：内核对象=ALPC 连接/通信端口与消息队列；拷贝次数=2 次（Section 视图 0 次）；阻塞/唤醒点=NtAlpcSendWaitReceivePort 等待队列（内部/未公开稳定 ABI，仅 L3 原理说明，应用应使用 RPC Runtime `ncalrpc`）；权限检查点=连接端口 ACL；生命周期=端口引用计数

```dot
digraph G_W_L3_02 {
  rankdir=TB; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-W-L3-02｜ALPC 端口对象与消息队列｜范式：结构化";
  subgraph cluster_objm { label="NT 对象管理器目录（权限检查点：连接端口 ACL）"; style=dashed; color="#c33";
    cp [shape=record,label="{连接端口 ALPC_PORT|命名、可 ACL|等待连接队列}"];
  }
  subgraph cluster_conn { label="内核对象：每次连接派生一对通信端口"; color="#36c";
    node [shape=record];
    sc [label="{服务端通信端口|消息队列/消息区|等待队列}"];
    cc [label="{客户端通信端口|消息队列/消息区|等待队列}"];
    sec [label="{Section 视图(大块)|共享映射 0 次拷贝}"];
  }
  subgraph cluster_etw { label="阻塞/唤醒点：NtAlpcSendWaitReceivePort（内部/未公开稳定 ABI，仅 L3 原理说明）+ IOCP/完成列表"; style=dotted;
    wq [shape=box,style=filled,fillcolor="#e6f0ff",label="等待回复/等待新消息/停止等待(ETW 五类事件)"];
    life [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：端口引用计数归零回收"];
  }
  cp -> sc [label="接受连接"]; cp -> cc [label="派生客户端端口"];
  cc -> sc [label="拷贝次数：2 次(用户↔内核)",ltail="cluster_conn"];
  sc -> sec [label="大块走 Section 视图：0 次"];
  sc -> wq; cc -> wq; wq -> sc [style=dashed,label="唤醒"];
  sc -> life; cc -> life;
}
```

#### G-W-L3-03｜Section 共享映射与拷贝路径｜语法 `mermaid`｜范式 `结构化`

关键标注要素：

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Unmapped
  Unmapped --> Mapped : MapViewOfFile（页表建立，无数据拷贝）
  Mapped --> Dirty : 进程写入共享页（COW 仅私有视图）
  Dirty --> Flushed : 由页框/文件支撑回写
  Flushed --> UnmappedAgain : UnmapViewOfFile
  UnmappedAgain --> [*]
  note right of Unmapped
    图 G-W-L3-03｜Section 共享映射与拷贝路径
    内核对象：Section 对象 + 页表项 + 共享物理页
    拷贝次数：0 次数据拷贝（缺页/映射成本另计）
    权限检查点：创建时 DACL 与完整性级别
    生命周期：Section handle 与映射引用计数归零
    阻塞/唤醒点：等待队列与完成通知
    范式：结构化
  end note
```

#### G-W-L3-04｜安全描述符/DACL/IL 检查路径｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：权限检查点与对象层次需 cluster 严格表达；按 11.3 第 5 行切 Graphviz

关键标注要素：内核对象=安全描述符与令牌；拷贝次数=0；阻塞/唤醒点=无；权限检查点=完整性级别→DACL ACE→授予访问掩码；生命周期=随对象

```dot
digraph G_W_L3_04 {
  rankdir=LR; fontname="WenQuanYi Micro Hei";
  label="图 G-W-L3-04｜安全描述符/DACL/IL 检查路径｜范式：结构化";
  subgraph cluster_check { label="权限检查点（内核对象：令牌 + 安全描述符）"; color="#c33"; style=dashed;
    node [shape=record];
    t [label="{令牌 Token|用户/组 SID|完整性级别 IL|特权与 AppContainer SID}"];
    sd [label="{安全描述符 SD|Owner/Group|DACL|SACL}"];
    il [label="完整性级别校验(低 IL 写入被拒)"];
    acl [label="DACL ACE 逐条匹配"];
    mask [label="授予访问掩码写入句柄表"];
  }
  t -> il -> acl -> mask; sd -> acl;
  bp [shape=box,style=filled,fillcolor="#e6f0ff",label="阻塞/唤醒点：无（命名解析同步完成）"];
  lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：随内核对象；拷贝次数：0"];
  mask -> bp; mask -> lf;
}
```

### 导航图

#### G-W-NAV-01｜Windows IPC 机制分层总览｜语法 `mermaid`｜范式 `结构化`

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
  NOTE["图 G-W-NAV-01｜Windows IPC 机制分层总览｜范式：结构化｜5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期"]
```

## 本档图预算表（逐行登记节选）

| 图编号 | 层/类别 | 机制族/内容 | 语法 | 切换理由 | 范式 | 关键标注要素 |
|---|---|---|---|---|---|---|
| G-W-L1-01 | L1 主流程图 | 剪贴板 / WM_COPYDATA / DDE | mermaid | — | 结构化 | 内核对象=剪贴板全局区 / 窗口消息队列；拷贝次数=2 次（用户→内核→用户）；阻塞/唤醒点=SendMessage 阻塞与消息泵唤醒；权限检查点=窗口站/桌面与 UIPI 消息过滤；生命周期=随进程/会话，显式清空或关闭 |
| G-W-L1-02 | L1 主流程图 | 文件映射 Section | mermaid | — | 结构化 | 内核对象=Section 对象 + 共享物理页；拷贝次数=0 次数据拷贝（缺页与映射成本另计）；阻塞/唤醒点=无内置阻塞，需另配事件/互斥体；权限检查点=创建时 DACL 与完整性级别；生命周期=handle 引用计数归零回收 |
| G-W-L1-03 | L1 主流程图 | Mailslots / Remote Mailslots | mermaid | — | 结构化 | 内核对象=Mailslot 伪文件（File 对象）+ 内存消息队列；拷贝次数=2 次（远程经 SMB1 事务封装）；阻塞/唤醒点=无送达确认；读端阻塞等待；权限检查点=SMB/NetBIOS 与 ACL（远程槽）；生命周期=服务器句柄关闭时队列销毁 |
| G-W-L1-04 | L1 主流程图 | 匿名 / 命名管道 | mermaid | — | 结构化 | 内核对象=管道文件系统对象与实例缓冲；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=读/写满时进入等待队列；权限检查点=CreateNamedPipe 的 DACL/模拟级别；生命周期=所有实例句柄关闭后回收 |
| G-W-L1-05 | L1 主流程图 | MSRPC / LRPC / LPC / ALPC | mermaid | — | 结构化 | 内核对象=ALPC 连接端口与通信端口对象；拷贝次数=2 次；大块走 Section 视图 0 次；阻塞/唤醒点=NtAlpcSendWaitReceivePort 合并发送等待（内部/未公开稳定 ABI，仅 L3 原理说明，应用应使用 RPC Runtime `ncalrpc`）；权限检查点=端口 ACL、RPC 认证级别与安全回调；生命周期=端口与连接对象引用计数回收 |
| G-W-L1-06 | L1 主流程图 | COM / DCOM / 进程外 COM | mermaid | — | 结构化 | 内核对象=COM 对象与 RPC 通道（本机 LRPC/ALPC）；拷贝次数=2 次（本机经 RPC 通道）；阻塞/唤醒点=同步调用等待回复、异步回调唤醒；权限检查点=启动/访问 ACL 与认证级别；生命周期=AddRef/Release 引用计数与宿主托管 |
| G-W-L1-07 | L1 主流程图 | 窗口消息与会话隔离 | mermaid | — | 结构化 | 内核对象=线程消息队列与窗口对象；拷贝次数=2 次（WM_COPYDATA 另含内存拷贝）；阻塞/唤醒点=消息泵阻塞等待队列非空；权限检查点=UIPI 完整性级别与会话隔离；生命周期=随窗口/线程销毁 |
| G-W-L1-08 | L1 主流程图 | Winsock / AF_UNIX / 回环 | mermaid | — | 结构化 | 内核对象=socket 对象与接收/发送队列；拷贝次数=2 次（用户↔内核）；阻塞/唤醒点=阻塞 recv / IOCP 完成唤醒；权限检查点=回环隔离策略与 AppContainer 能力；生命周期=套接字关闭后引用计数回收 |
| G-W-L1-09 | L1 主流程图 | App Services / AppContainer | mermaid | — | 结构化 | 内核对象=ValueSet 属性包与连接对象；拷贝次数=2 次（序列化后经内核通道）；阻塞/唤醒点=连接建立与请求响应等待；权限检查点=包标识、能力 SID 与独立命名对象命名空间；生命周期=连接关闭或宿主回收 |
| G-W-L1-10 | L1 主流程图 | 文件系统 / 注册表交换 | mermaid | — | 结构化 | 内核对象=文件对象 / 注册表键与缓存；拷贝次数=2 次（经缓存/落盘）；阻塞/唤醒点=RegNotifyChangeKeyValue 粗粒度通知；权限检查点=文件 DACL、键 DACL 与虚拟化视图；生命周期=文件/键持久，需显式删除 |
| G-W-L1-11 | L1 主流程图 | IOCP 完成通知 | mermaid | — | 结构化 | 内核对象=完成端口队列与关联句柄；拷贝次数=2 次（重叠 I/O 数据）；阻塞/唤醒点=线程在队列上阻塞并被唤醒；权限检查点=句柄打开时访问掩码；生命周期=关闭完成端口与所有关联句柄后回收 |
| G-W-L2-01 | L2 消息队列图 | Mailslot 数据报队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=Mailslot 伪文件（File 对象）/服务器句柄 + 内存消息队列；拷贝次数=2 次（写入经内核拷贝）；阻塞/唤醒点=读端阻塞等待数据报；权限检查点=Mailslot 名与 SMB/NetBIOS 权限域；生命周期=服务器句柄关闭即销毁 |
| G-W-L2-02 | L2 消息队列图 | ALPC 端口消息队列 | dot | Mermaid 仅有节点→边，无原生 cluster/rank/record/compound 严格层次与槽位；按 11.3 第 1 行切 Graphviz DOT | 结构化 | 内核对象=ALPC 连接端口/通信端口；拷贝次数=2 次；大块 Section 视图 0 次；阻塞/唤醒点=等待回复/等待新消息被唤醒；权限检查点=端口 ACL + RPC 认证级别；生命周期=端口引用计数归零回收 |
| G-W-L3-01 | L3 内核层 | NT 对象管理器/句柄表/命名目录 | mermaid | — | 结构化 | 对象管理器目录树与句柄表；拷贝次数=0（句柄复制）；权限检查点=SeAccessCheck+完整性级别；生命周期=引用计数归零；阻塞/唤醒点=无（命名解析同步） |
| G-W-L3-02 | L3 内核层 | ALPC 端口对象与消息队列 | dot | 内核对象与通信端口的严格层次需用 cluster/rank 表达；按 11.3 第 5 行切 Graphviz | 结构化 | 内核对象=ALPC 连接/通信端口与消息队列；拷贝次数=2 次（Section 视图 0 次）；阻塞/唤醒点=NtAlpcSendWaitReceivePort 等待队列（内部/未公开稳定 ABI，仅 L3 原理说明，应用应使用 RPC Runtime `ncalrpc`）；权限检查点=连接端口 ACL；生命周期=端口引用计数 |
| G-W-L3-03 | L3 内核层 | Section 共享映射与拷贝路径 | mermaid | — | 结构化 |  |
| G-W-L3-04 | L3 内核层 | 安全描述符/DACL/IL 检查路径 | dot | 权限检查点与对象层次需 cluster 严格表达；按 11.3 第 5 行切 Graphviz | 结构化 | 内核对象=安全描述符与令牌；拷贝次数=0；阻塞/唤醒点=无；权限检查点=完整性级别→DACL ACE→授予访问掩码；生命周期=随对象 |
| G-W-NAV-01 | 导航图 | Windows IPC 机制分层总览 | mermaid | — | 结构化 | 导航：分层模型 5 要素标注位置 |

---

## 本档大纲偏差核验摘要

> 完整登记见《三大系统IPC原理对比专题报告.md》§0；本档相关条目已就地修正。

| 编号 | 位置 | 修正要点 |
|---|---|---|
| 2 | 0.2/0.5/8.1 | 26H2=2026-09-29 属实；补写就地更新轴 24H2→25H2→26H2 与新设备轴 26H1 并行不合流 |
| 3 | 9-① | Remote Mailslots 官方措辞为「已弃用」（非「不再支持」）；25314 起默认禁用，未来可能移除 |
| 7/8/9 | 12.2.1 | 三条 URL 替换为现行规范入口/现行页，旧链接标注迁移状态 |
| 19 | 13.3.1 | ALPC、LRPC、Mailslot、AppContainer、File Mapping 等条目简介按官方译名对齐 |


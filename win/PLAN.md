# Windows 系统 IPC 实现研究 — 实施规划

- 状态：v0.1（初稿，待用户审核/修改；未获【正式开发】前不编写实现代码）
- 分支：`win`
- 开发目录：`win/`
- 计划落盘日期：2026-12-25
- 依据：`README.md`、`docs/Windows-IPC机制调研.md`

> 本文件只描述工程规划、验证矩阵、阶段划分与待审核事项；当前提交仅包含分支创建和本计划文件，不包含 CMake、源码、测试代码或对原调研文档的修改。

---

## 1. 环境与约束实测基线

| 项目 | 实测结果 |
|---|---|
| 仓库/分支 | 当前仓库为 `cross-os-ipc-lab`；已从 `main`（`7d6e38d`）创建并切换到 `win` 分支 |
| 开发目录 | `win/` 当前为空目录 |
| 操作系统 | Windows 11，OS 版本 `10.0.26300.0`（对应 26H2 分支；尚未安装 2026-12 最新累积更新 `26300.10253`），x64 |
| 运行环境 | 当前进程为非管理员用户 `ysm`，交互式会话 Session 1；`SeCreateGlobalPrivilege` 未授予 |
| 编译器 | Visual Studio Professional 2026 18.2.1；`cl.exe` 19.50.35723（MSVC v14.50 工具集，x64） |
| 构建工具 | CMake 4.4.4；生成器支持 `Visual Studio 18 2026`、`Ninja`；Ninja 1.13.2 可用 |
| Windows SDK | 10.0.26100.0；`midl.exe`、`rc.exe` 位于 SDK 10.0.26100.0 |
| 编程语言/依赖约束 | 纯 C17（`__STDC_VERSION__ == 201710L`）；禁止 C++ 源文件、C++ 编译器驱动、C++ 运行时/第三方库；仅用标准 C 库、Win32/SDK API 与系统导入库 |
| 其他 | PowerShell 7.6.0；Git 工作区在创建分支和落盘本计划前干净 |

### 1.1 对构建方案的含义

1. CMake 顶层工程放在 `win/CMakeLists.txt`，配置时 `-S win -B build/win`；`build/` 已被根 `.gitignore` 忽略。
2. 主推 `Visual Studio 18 2026` 生成器（无需手动进入开发者命令行），同时验证 `Ninja` 生成器可用；提供 `CMakePresets.json` 固化 Debug/Release 两套配置。
3. MSVC 下使用 `/std:c17`、`/utf-8`、`/W4`；定义 `UNICODE`、`_UNICODE`、`WIN32_LEAN_AND_MEAN`、`NOMINMAX`。不关闭安全警告；避免使用仅 C++ 可用的头/语法。
4. 每个机制独立静态库 + 独立测试可执行文件，避免单个模块失败阻塞全部构建；仅为运行时所需系统库设置 `target_link_libraries`（如 `kernel32`、`user32`、`gdi32`、`advapi32`、`ws2_32`、`rpcrt4`、`userenv`、`secur32`、`ole32`、`oleaut32`、`uuid` 等）。
5. CMake 中显式拒绝 C++ 源文件扩展名（只启用 `LANGUAGES C`），并加一个源码合规检查脚本：扫描 `win/` 下不存在 `.cpp/.cc/.cxx/.hpp/.hh`，且检查链接目标未引入第三方导入库。

---

## 2. 调研文档口径与适用范围

已完整读取 `docs/Windows-IPC机制调研.md`（正文 0–10 章、图组、图预算表与摘要），并读取 `README.md`。本计划采用以下口径：

- 调研文档的核心结论与当前 Windows 11 26H2 官方文档一致：版本节点（26H2 = 2026-09-29、26H1 = 2026-02-10 新设备轴、25H2、24H2）以及“Remote Mailslots 已弃用/默认禁用”“注册表不推荐用于新 IPC 协议”“AppContainer 独立命名对象命名空间与回环限制”等均已在本地环境复核官方页面。
- 本项目只实现**用户态、公开稳定、可由 MSVC C17 + Windows SDK 直接调用**的 Win32/Winsock/RPC/COM ABI。调研文档中属于 L3 内核机理的 `NtAlpc*`/`AlpcUnwait` 等内部符号只作为原理说明，不在实现中直接调用。
- 调研文档列出的“机制”既包含通用桌面 IPC，也包含已弃用/可选功能/需要包标识的机制。本计划对每类机制给出“实现并测试 / 探针记录 / 不适用说明”三级处理，不把无法在当前无管理员、无包标识、无第二台主机的环境里完成的项伪装成通过。

---

## 3. 对 `docs/Windows-IPC机制调研.md` 的审核发现（待用户审核后再修改原文件）

> 当前**未修改** `docs/Windows-IPC机制调研.md`。以下问题按“影响程度”分级，待用户逐条审核确认后，再单独提交文档修改。

### 3.1 已复核为正确的版本事实（无版本适用性错误）

| 文档断言 | 复核结果 |
|---|---|
| Windows 11 26H2 于 2026-09-29 进入正式发布频道，最新构建 `26300.10253`（2026-12-11） | 与 Microsoft Learn Windows 11 release information 页面一致 |
| 26H1 于 2026-02-10 上市，面向 2026 年初上市的新设备，不是 24H2/25H2 现有设备的就地更新 | 与官方页面一致；文档单独拆分“新设备轴/就地更新轴”是正确的 |
| 26H2 由 24H2/25H2 合格设备通过启用包交付，三者共享服务分支与代码库 | 与 2026-09-29 Windows Experience 博客内容一致 |
| Remote Mailslots 在 Win11 Insider Build 25314 起默认禁用，Server 2025 页措辞为“已弃用”而非“不再支持” | 与官方文档/博客一致 |
| 注册表无内建变更通知、只有粗粒度 `RegNotifyChangeKeyValue`，不推荐用于新 IPC 协议 | 与当前 Win32 Registry Functions、Windows apps IPC 页面一致 |
| AppContainer 独立命名对象命名空间、回环限制（LoopbackAccessRules 仅 TCP 不支持 UDP） | 与当前官方页面一致 |
| `ncalrpc` 端口名最多 53 字符、不得含反斜杠、不得带计算机名 | 与 MIDL `ncalrpc` 文档一致 |
| `WM_COPYDATA` 接收方不得释放/修改 `lParam` 指向内存，需要保留必须自行复制 | 与 Win32 `WM_COPYDATA` 文档一致 |
| 当前主机为 Windows 11 26300 分支，非管理员且无 `SeCreateGlobalPrivilege` | 实测；因此 `Global\` 对象创建与跨会话实验只能做“预期失败/受限”探针，不能在默认测试中要求成功 |

### 3.2 需要审核的文档修改候选（不阻塞计划审阅，但需单独确认）

| 编号 | 位置 | 发现 | 建议修改 | 性质 |
|---|---|---|---|---|
| D1 | 第 9 节引用 [7]，第 380 行 | URL 写作 `https://learn.microsoft.com/%20%20windows/win32/dataxchg/wm-copydata`，路径中包含两个 `%20`，缺少规范 locale 段；实测被 Learn 重定向/容错后仍返回 `WM_COPYDATA` 页，但作为正式引用不规范 | 改为 `https://learn.microsoft.com/en-us/windows/win32/dataxchg/wm-copydata` | 引用格式错误/低风险 |
| D2 | 第 9 节引用 [10]，第 389 行 | 使用已迁移的旧域名 `https://www.docs.microsoft.com/windows-server/security/rpc-interface-restrict`；实测可重定向到 Learn，但不是当前规范锚点 | 改为 `https://learn.microsoft.com/en-us/windows-server/security/rpc-interface-restrict` | 引用陈旧/低风险 |
| D3 | 第 9 节引用 [25]，第 434 行 | URL 末尾带 `()`：`.../how-to-get-windows-11-2026-update()`；实测可跳到规范页，但原始字符串含非 URL 括号，且正文引文与博客内容相符 | 改为 `https://blogs.windows.com/windowsexperience/2026/09/29/how-to-get-windows-11-2026-update/` | 引用格式错误/低风险 |
| D4 | 第 2.4 节表格、G-W-L1-03、G-W-L2-01、第 9 节 [5] 相关表述 | 将 Mailslot 描述为“Mailslot 内核对象”；官方 `About Mailslots` 定义为 “pseudofile that resides in memory”，通过标准文件函数访问，并非一个名为 Mailslot 的公开内核对象类型 | 建议改为“Mailslot 伪文件（由 mailslot 文件系统实现，以文件句柄/File 对象访问）+ 内存消息队列”，图中相应标签同步调整 | 技术表述精度问题（建议改） |
| D5 | 第 2.6 节、G-W-L1-05、G-W-L3-02 | 图中将 `NtAlpcSendWaitReceivePort` 作为阻塞/唤醒点标注；该名称为 ntdll/ALPC 内部实现层符号，正文也明确 `NtAlpc*` 不是公开稳定编程面，容易让读者误以为可直接链接调用 | 保留原理示意时加注“内部/未公开稳定 ABI，仅用于 L3 说明，应用应使用 RPC Runtime（`ncalrpc`）”；或改用“ALPC 端口消息等待/完成通知”抽象表述 | 技术表述边界问题（建议改） |
| D6 | 第 9 节引用表 [28]、[29] 与正文引用覆盖 | [28]、[29] 在正文中没有出现 `[28]`/`[29]` 引用标记；其中 [29] 对应“若只本地使用命名管道应拒绝 `NT AUTHORITY\NETWORK`”的论断，正文该句只标了 [3] | 将 [29] 补标到第 2.5 节远程暴露/本地化建议处；[28] 与 [3][20] 内容重复，可删去或补到 UWP/注册表段落 | 引用完整性（低风险） |
| D7 | 第 4 章版本矩阵表头 | 表头将 `25H2 / 26H1 / 26H2` 合并在同一列，虽然下方“版本轴锚点”已说明 26H1 是独立新设备轴（不入列就地更新轴），但单看矩阵容易误读 | 建议将表头拆成 `25H2`、`26H1（新设备轴）`、`26H2` 三列，或在每格加轴说明 | 可读性改进（可选） |

> 说明：D1–D3 均属引用规范问题，不改变事实结论；D4–D7 属表述/引用结构问题。若用户认为 D4、D5 属于过度吹毛求疵，可仅执行 D1–D3、D6。所有改动都需用户确认后再提交，不在此计划阶段修改。

### 3.3 当前环境适用性限制（不是文档错误，但要写进结果）

- 当前主机为普通非管理员用户，无法创建 `Global\` 内核对象（预期 `ERROR_ACCESS_DENIED`）或运行 Session 0 服务；跨 Session/跨桌面实验只能做只读环境检查和跳过说明。
- 当前进程无包标识（预期 `GetCurrentPackageFullName` 返回 `APPMODEL_ERROR_NO_PACKAGE`），也没有 UWP/MSIX 打包工程，因此 App Services/UWP `LoopbackAccessRules` 不能在本仓库以纯 C 独立完成；计划用探针验证限制并记录，不伪造 AppContainer 运行通过。
- 无第二台主机且不启用 SMB 远程共享，因此远端命名管道、远程 RPC、远程 DCOM、远程 Mailslots 不做跨机验证；本地回环路径覆盖到 `localhost`/TCP/UDP/AF_UNIX/`ncalrpc`。
- 当前不是管理员且权限中没有 `SeImpersonatePrivilege`（实测特权输出仅含普通用户特权），命名管道客户端模拟只做 API 调用尝试并记录预期权限错误，不将失败误判为实现缺陷。

---

## 4. 目标、范围与完成定义

### 4.1 总目标

在 `win/` 中建立一个可重复构建、可自动测试、纯 C17、无第三方库的 Windows IPC 实验工程，逐一实现并验证调研文档中的 Windows IPC 机制，并在 `win/RESULTS.md` 记录每项机制在当前 Windows 11 26H2 + MSVC 环境下的真实行为、证据、限制和适用结论。

### 4.2 纳入范围（详见第 5 章覆盖矩阵）

1. 同步原语/句柄基础：命名事件、互斥体、信号量、可等待计时器、进程/线程句柄等待、句柄继承与 `DuplicateHandle`。
2. 共享内存：页文件支持的命名 Section、文件映射、只读/写时复制视图、事件/互斥同步。
3. 管道：匿名管道（父子句柄继承/stdio 重定向）、命名管道（字节/消息模式、重叠 I/O、多实例、模拟探测、本地化 DACL）。
4. 邮件槽：本地 Mailslot 的消息边界/最大长度/生命周期；Remote Mailslots 仅做弃用探针。
5. 套接字：Winsock TCP/UDP 回环（IPv4/IPv6）、AF_UNIX `SOCK_STREAM` 路径名；对 `SOCK_DGRAM` 等未支持特性做能力探针。
6. 窗口消息/UI 数据交换：`SendMessage`/`PostMessage`、`WM_COPYDATA`、消息循环、窗口发现、`UIPI` 边界说明；剪贴板（含自定义格式/延迟渲染演示，默认需显式开关才运行）；DDE（DDEML）兼容性实验。
7. 结构化调用：MSRPC `ncalrpc` 本地端点（MIDL 生成 C 存根）；COM 进程外 LocalServer（HKCU 注册、MIDL 代理/存根或等价纯 C 方案）；可选 RPC 的其他本机协议序列做扩展验证。
8. 文件系统/注册表交换：临时文件 + 原子替换 + `LockFileEx` + `ReadDirectoryChangesW`/`FindFirstChangeNotificationW`；`HKCU` 沙箱键 + `RegNotifyChangeKeyValue`。
9. IOCP：完成端口创建/关联句柄、重叠命名管道、`GetQueuedCompletionStatus`、`PostQueuedCompletionStatus`、跨进程共享完成端口句柄。
10. 探针类：Network DDE、Remote Mailslots、MSMQ 可选功能、AppContainer/包标识、`Global\` 命名空间权限等只读/无破坏探针。

### 4.3 明确不做/降级的范围

| 项目 | 处理方式 | 原因 |
|---|---|---|
| 直接调用 `NtAlpc*`/未公开 LPC/LRPC 系统调用 | 不实现；通过 RPC `ncalrpc` 间接覆盖 | 非公开稳定 ABI，不应写入应用代码 |
| Windows 服务、Session 0 跨会话实际通信 | 文档化 + 当前会话/会话 ID 探针；不创建服务 | 需要管理员/服务安装，当前非管理员 |
| 远程 DCOM / 远程 RPC / 跨机命名管道 | 不做跨机测试；本机回环/本地协议序列覆盖 | 无第二主机，且网络策略不可控 |
| 完整 UWP App Service、MSIX 打包的 WinRT 应用 | 仅做包标识/AppContainer 能力探针 | 需要打包工程与包身份，超出纯 Win32 C 控制台工程 |
| MSMQ 完整收发 | 仅当本机已安装可选组件时做加载/探测，否则说明缺失 | MSMQ 非默认安装的可选组件，依赖 COM/队列服务 |
| Network DDE 实现 | 仅探测 `nddeapi.dll` 存在性与调用结果 | 官方已不支持/返回 `NDDE_NOT_IMPLEMENTED` |
| Remote Mailslots 实现 | 仅探测远程路径失败/3025 | 已弃用，默认禁用 |

### 4.4 完成定义（Definition of Done）

- [ ] `win/` 下仅含纯 C17 源文件（`.c`/`.h`），无 C++ 源文件、无 C++ 库/第三方库依赖。
- [ ] `cmake -S win -B build/win -G "Visual Studio 18 2026" -A x64` 配置成功；Debug 与 Release 均可用 MSVC 19.50 / v14.50 构建。
- [ ] 所有纳入的机制均有对应实现模块、跨进程测试（或明确的环境探针/跳过原因）和命令行演示入口。
- [ ] `ctest --test-dir build/win -C Debug --output-on-failure` 默认环境下无 FAIL；因环境限制的测试以 CTest SKIP 退出码 77 明确报告，不伪造通过。
- [ ] 测试结束后无残留临时目录、命名对象、HKCU 注册表项、AF_UNIX socket 文件、子进程。
- [ ] `win/RESULTS.md` 记录环境、每机制结果、实际错误码、限制与当前 Windows 版本适用结论；`win/README.md` 记录构建/运行/测试参数。
- [ ] 对调研文档的修改只有经过用户审核的 D1–D7 条目，并单独提交。

---

## 5. Windows IPC 机制覆盖矩阵

> 优先级：P0 = 必须实现并自动测试；P1 = 必须实现并测试，允许因当前环境 SKIP 并记录实际错误；P2 = 探针/演示为主，不作强制通过门槛。  
> “测试进程模型”默认采用双进程（同一测试可执行文件以 `--child <role>` 启动），更贴近真实 IPC；同进程多线程仅用于消息泵/回调辅助或演示。

| 模块 | 机制/形态 | 关键 API（计划使用） | 进程/验证方式 | 优先级 | 备注 |
|---|---|---|---|---|---|
| M01 | 命名事件 | `CreateEventExW`/`OpenEventW`/`SetEvent`/`ResetEvent`/`WaitForSingleObject` | 父子双进程：子进程等待、父进程信号；自动/手动重置 | P0 | 也测 `Local\` 前缀；`Global\` 仅探针 |
| M01 | 互斥体（Mutex） | `CreateMutexW`/`OpenMutexW`/`ReleaseMutex`/`WaitForSingleObject` | 双进程竞争 + 持有者异常终止后的 `WAIT_ABANDONED` | P0 | 验证跨进程所有权与放弃语义 |
| M01 | 信号量 | `CreateSemaphoreExW`/`OpenSemaphoreW`/`ReleaseSemaphore`/`WaitForSingleObject` | 双进程生产者/消费者令牌计数 | P0 | 校验最大计数与超时 |
| M01 | 可等待计时器 | `CreateWaitableTimerExW`/`OpenWaitableTimerW`/`SetWaitableTimer` | 双进程定时唤醒；相对/绝对时间 | P0 | 注意高精度定时与系统电源状态 |
| M01 | 进程/线程句柄等待 | `OpenProcess`/`WaitForSingleObject`/`GetExitCodeProcess` | 父进程等待子进程退出码 | P0 | 作为句柄同步基线，不单列 IPC 通道 |
| M02 | 句柄继承/显式传递 | `SECURITY_ATTRIBUTES`、`STARTUPINFOEXW` + `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`、`DuplicateHandle`、`CloseHandle` | 父进程创建可继承命名对象/管道端点，子进程按继承句柄或 `Open*` 打开 | P0 | 校验仅预期句柄被继承；同时测 `DuplicateHandle` 同进程/子进程 |
| M03 | 页文件命名共享内存（Section） | `CreateFileMappingW(INVALID_HANDLE_VALUE,...)`、`OpenFileMappingW`、`MapViewOfFile`、`UnmapViewOfFile`、`FlushViewOfFile` | 双进程通过命名 Section 共享大块数据（≥1 MiB），以 M01 互斥/事件同步 | P0 | 校验 0 拷贝读写语义、视图长度/偏移边界 |
| M03 | 文件映射（file-backed）与视图保护 | `CreateFileW` + `CreateFileMappingW` + `MapViewOfFile` | 双进程：一个写、另一个 `PAGE_READONLY` / `PAGE_WRITECOPY` 读；验证私有写不回流 | P0 | 临时文件在 `%TEMP%` 下并清理 |
| M03 | 命名对象前缀/权限 | `Local\`/`Global\`、显式 DACL（`SetSecurityInfo`/`ConvertStringSecurityDescriptorToSecurityDescriptorW`） | 同会话 `Local\` 成功；`Global\` 预期因缺 `SeCreateGlobalPrivilege` 失败并记录 | P1 | 本地 DACL 构造 + 权限查询；不要求管理员权限 |
| M04 | 匿名管道 | `CreatePipe`、`STARTUPINFO` 重定向、`ReadFile`/`WriteFile` | 父进程与子进程双向（两条匿名管道）交换定长/变长数据；子进程退出回收 | P0 | 仅亲缘进程，验证句柄继承 |
| M04 | 命名管道（字节模式） | `CreateNamedPipeW`、`ConnectNamedPipe`、`CreateFileW`、`ReadFile`/`WriteFile`、`DisconnectNamedPipe` | 服务端/客户端双进程；多客户端实例；字节流边界需自建帧 | P0 | 本机 `\\.\pipe\IPCLab_<pid>_<n>` 唯一名 |
| M04 | 命名管道（消息模式） | `PIPE_TYPE_MESSAGE`、`GetNamedPipeInfo`/`GetNamedPipeMessageMode` 行为验证 | 双进程发送不等长消息，验证边界与超长缓冲 | P0 | 检查可观测的 `ReadFile` 消息截断/`ERROR_MORE_DATA` |
| M04 | 命名管道重叠 I/O + 完成端口 | `FILE_FLAG_OVERLAPPED` + IOCP（见 M11） | 双进程异步连接/读写并由完成端口唤醒 | P0 | 与 M11 联调 |
| M04 | 命名管道 DACL/本地化与客户端模拟 | 显式 SD/DACL；`ImpersonateNamedPipeClient` | 构造仅本用户/拒绝 `NT AUTHORITY\NETWORK` 的 DACL 并验证打开；客户端模拟调用记录预期权限错误 | P1 | 当前无 `SeImpersonatePrivilege`，模拟按 SKIP 处理 |
| M05 | 本地 Mailslot | `CreateMailslotW`、`GetMailslotInfoW`、`SetMailslotInfoW`、`CreateFileW("\\\\.\\mailslot\\...")`、`WriteFile`/`ReadFile` | 双进程：服务端创建槽，客户端写入多条消息；验证消息边界、队列/大小限制、关闭句柄回收 | P0 | 官方定义为伪文件、单向；读端阻塞用线程/超时保护 |
| M06 | Winsock TCP 回环 | `WSAStartup`、`socket(AF_INET/AF_INET6, SOCK_STREAM)`、`bind("127.0.0.1"/"::1")`、`listen`/`accept`/`connect`/`send`/`recv`、`shutdown`/`closesocket` | 双进程；服务端端口由系统分配（`bind` 端口 0）并经临时握手文件/标准输出传给客户端 | P0 | 校验 IPv4 与 IPv6（若系统禁用 IPv6 则记录 SKIP）；`SO_EXCLUSIVEADDRUSE`，设置收发超时 |
| M06 | Winsock UDP 回环 | `socket(AF_INET/AF_INET6, SOCK_DGRAM)`、`sendto`/`recvfrom` | 双进程回声/多数据报边界验证 | P0 | 无连接、无顺序/重传保证；仅本机 |
| M06 | Winsock 句柄共享 | `WSADuplicateSocketW` + 跨进程 socket 句柄 | 双进程共享同一 socket 句柄做接收/发送（可选） | P2 | 需要句柄传递，作为 Winsock 能力扩展 |
| M07 | AF_UNIX（`SOCK_STREAM`） | `socket(AF_UNIX, SOCK_STREAM, 0)`、`bind` 路径、`listen`/`accept`/`connect`、`send`/`recv` | 双进程路径名 socket（`%TEMP%` 下短路径）；清理 socket 文件 | P0 | Windows 10 17063+；验证路径长度上限 |
| M07 | AF_UNIX 未支持/边界能力探针 | `socket(AF_UNIX, SOCK_DGRAM/SOCK_SEQPACKET, 0)`、`WSASendMsg` 辅助数据探测 | 记录实际 `WSAGetLastError()`；不将失败当产品缺陷 | P1 | 对照调研文档 §2.9 与当前系统行为 |
| M08 | 窗口消息（隐藏/消息窗口） | `RegisterClassExW`、`CreateWindowExW(HWND_MESSAGE)`、消息循环、`SendMessageTimeoutW`、`PostMessageW`、`FindWindowW`/`EnumWindows` | 双进程：接收方创建消息窗口并泵消息；发送方按窗口名/类名查找并同步/异步投递 | P0 | 仅同一桌面/Session；`SendMessage` 使用带超时变体避免挂死 |
| M08 | `WM_COPYDATA` | `COPYDATASTRUCT`、`SendMessageTimeoutW(WM_COPYDATA, ...)` | 双进程传递只读字节块；验证接收方不释放内存、发送方数据不可变、跨进程复制 | P0 | 与 M08 共用消息窗口；检查接收数据生命周期 |
| M09 | 剪贴板（自定义格式） | `RegisterClipboardFormatW`、`OpenClipboard`、`EmptyClipboard`、`SetClipboardData`、`GetClipboardData`、`GlobalAlloc(GMEM_MOVEABLE)`、`CloseClipboard` | 双进程或单进程双线程；默认 `SKIP`，仅 `IPC_LAB_ALLOW_CLIPBOARD=1` 时运行 | P1 | **会清空当前用户剪贴板**；默认不破坏用户数据，测试用自定义格式并在退出前清理 |
| M09 | 剪贴板延迟渲染 | `WM_RENDERFORMAT`/`WM_RENDERALLFORMATS` + 消息窗口 | 手动/开关触发的演示模式，验证所有者窗口收到渲染请求 | P2 | 依赖交互式桌面与消息泵；不适合作为无副作用自动测试 |
| M10 | DDEML（DDE） | `DdeInitializeW`、`DdeCreateStringHandleW`、`DdeNameServiceW`、DDE 回调、`DdeConnect`/`DdeClientTransaction`、`DdeFreeStringHandle`、`DdeUninitialize` | 双进程（服务端消息循环 + 客户端事务）；验证连接/请求/断开 | P1 | 遗留互操作；如消息循环/服务名在当前桌面不可用则 SKIP |
| M11 | IOCP 完成通知与重叠 I/O | `CreateIoCompletionPort`、`GetQueuedCompletionStatus`、`PostQueuedCompletionStatus`、`OVERLAPPED`、`CancelIoEx` | 双进程：服务端命名管道重叠 I/O + IOCP；自定义完成包作为停止哨兵；子进程通过继承/`DuplicateHandle` 使用同一 IOCP 句柄 | P0 | 验证完成键/`lpOverlapped` 原样返回、超时/取消安全退出 |
| M12 | 文件系统交换 | `CreateFileW` + 共享模式、`LockFileEx`/`UnlockFileEx`、`MoveFileExW(MOVEFILE_REPLACE_EXISTING)`、`ReadDirectoryChangesW`、`FindFirstChangeNotificationW` | 双进程：写方原子替换/加锁写，读方监听目录变化后读取；验证锁冲突与清理 | P1 | 文件落盘延迟与缓存语义；用 `%TEMP%` 隔离 |
| M12 | 注册表交换 | `RegCreateKeyExW`、`RegSetValueExW`、`RegQueryValueExW`、`RegNotifyChangeKeyValue`、`RegDeleteTreeW` | 双进程：一个写 HKCU 沙箱键，另一个等待通知并读取；结束删除整个测试键 | P1 | 文档明确不推荐；仅验证兼容行为，键名 `HKCU\Software\IPCLab\Test-<pid>-<rand>` |
| M13 | MSRPC `ncalrpc` | MIDL `.idl` 生成 C 客户端/服务端存根；`RpcServerUseProtseqEpW(L"ncalrpc")`、`RpcServerRegisterIf*`、`RpcServerListen`、`RpcStringBindingComposeW`、`RpcBindingFromStringBindingW`、`RpcBindingSetAuthInfoExW`（可选） | 双进程：服务端注册唯一端点并等待，客户端绑定调用；验证定长/字符串/大数组参数、错误码、停止监听 | P0 | 关键工具链风险：先做 MIDL + C17 + MSVC 最小验证；不直接调用 ALPC 私有 API |
| M13 | RPC 其他本机协议序列（扩展） | 同一 IDL：`ncacn_np`（本机命名管道）与 `ncacn_ip_tcp`（127.0.0.1） | 双进程各跑一组，记录是否成功及错误；如系统/防火墙阻止则 SKIP | P2 | 覆盖调研文档协议序列分类；不作为必需门槛 |
| M14 | 进程外 COM LocalServer | MIDL 接口 + `IClassFactory`/`IUnknown`、`CoInitializeEx`、`CoRegisterClassObject`、`CoCreateInstance(CLSCTX_LOCAL_SERVER)`、HKCU 注册 `LocalServer32`、MIDL 代理/存根 DLL 或 `IDispatch` 替代方案 | 双进程：COM 启动器/测试客户端经 HKCU 注册激活 LocalServer.exe 并完成一次跨进程方法调用；清理 HKCU 键与进程 | P0（带前置可行性闸门） | 纯 C + MSVC 下验证 MIDL 生成代理/存根 DLL；若代理/存根注册不可行则启用备选方案并先向用户报告 |
| M15 | Network DDE（遗留探针） | `LoadLibraryW(L"nddeapi.dll")` + `GetProcAddress` 探测；可选调用安全只读探测 | 单进程探针，记录 DLL 存在性/错误码 | P2 | 不实现；预期不可用/`NDDE_NOT_IMPLEMENTED` |
| M15 | Remote Mailslots（遗留探针） | 本地 Mailslot 服务端存在时，尝试 `CreateFileW(L"\\\\localhost\\mailslot\\...")` 或等效远程路径写入 | 探针记录错误码（如 3025/网络错误）；不因探测失败而 FAIL | P2 | 官方默认禁用/已弃用；不打开 SMB1 或修改系统配置 |
| M15 | AppContainer / 包标识探针 | `GetCurrentPackageFullName`、`GetCurrentApplicationUserModelId`、`DeriveAppContainerSidFromAppContainerName`、`ConvertSidToStringSidW`；可选 `CreateAppContainerProfile`/`DeleteAppContainerProfile` 权限试探 | 探针记录当前进程无包身份；仅在可创建临时 profile 且可清理时做隔离/ACL 观察 | P2 | 不实现完整 UWP App Services；若 profile 创建需权限则 SKIP |
| M15 | MSMQ / 其他可选组件探针 | `LoadLibraryW(L"msmq.dll")`/注册表存在性探测 | 单进程记录是否安装；不实现队列收发 | P2 | 避免依赖可选 Windows 功能 |
| M16 | 异步通知/句柄能力汇总 | `WaitForMultipleObjects`、`RegisterWaitForSingleObject`（可选）、`SetThreadpoolWait`（可选） | 作为 M01/M11 的辅助，验证多对象等待与线程池回调 | P2 | 若引入则只使用系统 API，不引入第三方线程库 |

---

## 6. 工程目录与构建设计

### 6.1 计划目录结构

```text
win/
  PLAN.md                       # 本计划（当前唯一文件）
  CMakeLists.txt                # 顶层工程：LANGUAGES C，C17，MSVC 选项，CTest
  CMakePresets.json             # Visual Studio 18 2026 Debug/Release
  cmake/
    compiler_checks.cmake       # MSVC/C17 标志与警告策略、禁止 C++
    midl.cmake                  # MIDL 生成代码/代理存根的复用函数
  include/ipc_lab/
    common.h                    # 基础宏、Wide 字符串辅助、唯一名称生成
    error.h                     # Win32/WSA/HRESULT/RPC 错误格式化
    test.h                      # 轻量测试框架公开接口
    harness.h                   # 子进程启动、Job 超时、继承句柄、临时目录
    sync_objects.h
    handle_passing.h
    shared_memory.h
    anonymous_pipe.h
    named_pipe.h
    mailslot.h
    winsock_ipc.h
    af_unix_ipc.h
    window_messages.h
    clipboard_ipc.h
    dde_ipc.h
    iocp_ipc.h
    rpc_ipc.h                   # 声明 RPC 接口的 C 调用封装（MIDL 生成头引用）
    com_ipc.h
    filesystem_ipc.h
    registry_ipc.h
    probes.h
  src/
    common/
      error.c
      common.c
      test.c
      harness.c
    ipc/
      sync_objects.c
      handle_passing.c
      shared_memory.c
      anonymous_pipe.c
      named_pipe.c
      mailslot.c
      winsock_ipc.c
      af_unix_ipc.c
      window_messages.c
      clipboard_ipc.c
      dde_ipc.c
      iocp_ipc.c
      filesystem_ipc.c
      registry_ipc.c
      probes.c
    rpc/
      ipc_lab_rpc.idl           # ncalrpc 接口定义
      rpc_client.c
      rpc_server.c
    com/
      ipc_lab_com.idl           # 进程外 COM 接口定义
      com_server.c
      com_factory.c
      com_client.c
      dllmain.c                 # 代理/存根 DLL 或由 MIDL 生成替代
  apps/
    ipc_demo.c                  # 统一角色化演示程序：--mechanism --role ...
  tests/
    test_main_common.c          # 可选公共入口/测试注册辅助
    test_sync_objects.c
    test_handle_passing.c
    test_shared_memory.c
    test_anonymous_pipe.c
    test_named_pipe.c
    test_mailslot.c
    test_winsock_ipc.c
    test_af_unix_ipc.c
    test_window_messages.c
    test_clipboard_ipc.c
    test_dde_ipc.c
    test_iocp_ipc.c
    test_filesystem_ipc.c
    test_registry_ipc.c
    test_rpc_ncalrpc.c
    test_com_out_of_proc.c
    test_probes.c
  scripts/
    build.ps1                   # 可选：统一配置/构建/CTest 入口
    check-pure-c.ps1            # 扫描源文件扩展名与禁止第三方库
    run-all.ps1                 # 输出测试矩阵与结果摘要
  README.md                     # 开发完成后补充：环境、构建、运行、标签、注意事项
  RESULTS.md                    # 开发完成后输出：实测结果与 Windows 26H2 适用结论
```

> 说明：`tests/` 中每个可执行文件内部复用 `test.c` 的断言/跳过机制，同时以 `--child <role>` 支持双进程测试，不引入 Python/C++ 测试框架。

### 6.2 构建与语言规则

- CMake 顶层只声明 `project(cross_os_ipc_lab_win LANGUAGES C)`；严禁 `enable_language(CXX)`。
- `CMAKE_C_STANDARD 17`、`CMAKE_C_STANDARD_REQUIRED ON`、`CMAKE_C_EXTENSIONS OFF`；MSVC 目标使用 `/std:c17`。
- 所有源文件 UTF-8（`.editorconfig` 要求 LF/UTF-8）；`/utf-8` 确保中文注释和错误消息编码一致；项目内输出采用宽字符 API 与 `WideCharToMultiByte`/`WriteConsoleW` 封装，避免控制台代码页乱码。
- 编译器警告：`/W4`；对未使用参数用 `(void)param` 或规范化的宏处理；不全局 `/WX`，但对新代码逐步清零警告。可选在 Release 构建启用 `/analyze` 作为报告项，不作为默认阻塞。
- 配置：
  - 默认：`cmake -S win -B build/win -G "Visual Studio 18 2026" -A x64`
  - 构建：`cmake --build build/win --config Debug`
  - 测试：`ctest --test-dir build/win -C Debug --output-on-failure`
  - 可选 Ninja：在 `VsDevCmd.bat -arch=x64` 环境执行 `cmake -S win -B build/win-ninja -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build/win-ninja`
- CMake 脚本中为每个 MIDL 目标生成文件建立依赖，生成目录放构建树，避免污染源码树。
- 连接器明确使用系统库；不设置 `CMAKE_CXX_*`，不链接 C++ 运行库；MSVC C 编译目标默认使用 `/MDd`（Debug）或 `/MD`（Release），确保只有 C 运行时。

### 6.3 MIDL / RPC / COM 构建注意

- RPC 目标：MIDL 生成头文件、客户端存根、服务端存根（`/header`、`/client`、`/server`、`/out`），源文件扩展名为 `.c`，由 C 编译器编译并链接 `rpcrt4.lib`。
- COM 目标：优先使用 MIDL 生成代理/存根（`*_i.c`、`*_p.c`、`*_ps.c`、`dlldata.c` 等）并编成 `ipc_lab_com_proxy.dll`；客户端/服务端通过 HKCU 的 `Interface\{IID}\ProxyStubClsid32` 与 `CLSID\{ProxyClsid}\InprocServer32` 注册。若 MIDL 18.x/当前 SDK 生成物在纯 C 下需要额外胶水，先做最小 spike 验证；若仍不可行，改用 `[oleautomation]`/`IDispatch` + `oleaut32` 标准封送，并在 `RESULTS.md` 记录选择。
- COM LocalServer 注册只在 `HKCU\Software\Classes\CLSID\{测试专用固定 IID/CLSID}\LocalServer32` 与 Interface 键进行；测试前后都清理，避免影响系统全局 COM 注册。
- 所有 MIDL 生成代码只进入构建目录；不提交生成产物。

---

## 7. 公共基础设计（纯 C）

### 7.1 测试框架

- 自建轻量头文件/实现：`test.h` + `test.c`，无第三方依赖。
- 能力：`IPC_TEST_RUN`、`IPC_ASSERT`、`IPC_ASSERT_MSG`、`IPC_ASSERT_WIN32(truth)`、`IPC_SKIP(reason)`；输出 `[PASS]/[FAIL]/[SKIP]`、文件行号、Win32 错误码及 `FormatMessageW` 文本。
- 退出码：全通过 0；纯跳过 77（CTest `SKIP_RETURN_CODE 77`）；任一失败 1。混合 pass+skip 返回 0 但在摘要中列出 skip。
- 不使用 `setjmp/longjmp` 掩盖资源清理；每个测试用例采用 `goto cleanup` 单出口，确保句柄/注册表/临时文件/子进程在失败时也清理。

### 7.2 双进程测试夹具

- `harness_spawn_child(exe, args, inherit_handles[], timeout_ms)`：
  - 使用 `CreateProcessW` + `STARTUPINFOEXW` 显式句柄列表（`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`），只继承需要的句柄。
  - 将子进程加入带 `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE` 的 Job Object；测试结束或超时用 `TerminateJobObject` 兜底，避免僵尸进程。
  - 父进程等待带超时；超时判为 FAIL 并终止 Job；记录子进程退出码。
  - 子进程角色通过命令行参数与唯一对象名通信；跨进程端口/路径传递优先用继承的匿名管道或共享内存，测试内部避免依赖易冲突的固定路径。
- 每个测试用唯一实例名：机制名 + 当前 PID + `GetTickCount64`/计数器/随机 GUID（`CoCreateGuid` 转字符串或轻量随机），避免并行 CTest 名称碰撞。
- 所有跨进程等待有上限（默认 10–30 秒）；接收/连接/读写按语义设置 `TIMEOUT` 或 CTest 整体超时（建议每个测试 60 秒，GUI/COM 可 120 秒）。

### 7.3 命名对象、安全与清理

- 所有测试对象优先使用 `Local\IPCLab_<...>` 或未加前缀的会话内唯一名称；`Global\` 仅做权限探针并预期当前普通用户失败。
- 需要显式 DACL 的实验：用 `ConvertStringSecurityDescriptorToSecurityDescriptorW` 或 `EXPLICIT_ACCESS_W` + 当前用户 SID 构造；不授予 `Everyone` 宽权限（除为了复现特定文档语义且清理及时）。
- 临时文件/目录统一在 `%TEMP%\ipc-lab-<pid>-<counter>` 创建；通过 `test` 清理函数递归删除；AF_UNIX socket 文件必须 `closesocket` 后 `DeleteFileW`。
- 注册表仅在 `HKCU\Software\IPCLab\` 下读写，测试结束（包括失败路径）调用 `RegDeleteTreeW`；不触碰系统键与 `HKLM`。
- 剪贴板测试默认跳过；仅当环境变量 `IPC_LAB_ALLOW_CLIPBOARD=1` 时运行，并在测试前提示“会修改当前剪贴板”，测试使用私有格式并清理；不自动备份/恢复整个剪贴板（无法无损恢复全部格式）。

### 7.4 统一错误与日志

- `error.c` 提供 `ipc_format_win32(DWORD)`、`ipc_format_wsa(int)`、`ipc_format_hresult(HRESULT)`、`ipc_format_rpc(unsigned)` 与 `ipc_last_error_string`。
- 日志同时写控制台并以 UTF-8 输出，避免中文乱码；测试日志前缀包含机制 ID 和角色（`PARENT`/`CHILD`）。
- 记录实际错误码和系统版本（`RtlGetVersion`/`GetVersionEx` 的兼容封装，或 `GetFileVersionInfo` 读 `kernel32.dll`）到一个机器可解析的 `RESULTS` 小节，以便对照调研文档。

---

## 8. 分阶段实施计划

> 当前阶段（v0.1）只完成规划与分支创建。以下阶段全部在收到用户【正式开发】指令后执行。每个阶段末尾提交一次 Git commit，提交信息使用 `feat(win): ...` / `test(win): ...` / `docs(win): ...` 风格；不修改 `main`、`ubuntu/`、`macos/` 及 `docs/` 原文件（文档修改另按第 11 节流程）。

### Phase 0：规划与环境核验（当前，已完成初稿）

- [x] 读取 `README.md` 与 `docs/Windows-IPC机制调研.md`。
- [x] 核验当前 Windows/MSVC/CMake/SDK/会话/权限环境。
- [x] 创建 `win` 分支与 `win/` 目录。
- [x] 落盘 `win/PLAN.md`（不写代码）。
- [ ] 等待用户对计划与 D1–D7 文档问题清单审核；按反馈持续修订本计划。

**退出门槛**：用户确认计划，或给出修改意见完成迭代并再次落盘。

### Phase 1：构建骨架 + 工具链/API 可行性闸门

交付：
1. `win/CMakeLists.txt`、`CMakePresets.json`、`cmake/compiler_checks.cmake`、`cmake/midl.cmake`。
2. `common` 库：`error.c`、`common.c`、`test.c`、`harness.c`。
3. `scripts/check-pure-c.ps1` 与最小 C17 编译测试（验证 `/std:c17`、中文字符串、宽字符 API、`__STDC_VERSION__`）。
4. 工具链 spike（不承诺最终功能）：
   - MIDL 生成最小 RPC `ncalrpc` 接口并在 MSVC C 下编译、启动、调用、退出。
   - 检查 `CoCreateGuid`、HKCU 注册表读写、窗口创建、Winsock 初始化、`ReadDirectoryChangesW` 在本机非管理员 Session 1 的可用性。
   - 检查 `midl.exe` 对 COM 代理/存根的生成物与 C 编译兼容性；记录结论与后续方案。
5. 建立 CTest 标签和公共 skip 约定。

**验收/退出门槛**：
- Debug/Release 空壳测试可配置、构建、运行；`check-pure-c.ps1` 通过。
- `ncalrpc` 最小调用成功；COM 代理/存根工具链结论明确。若 COM 方案有阻塞，先提交 spike 结论给用户确认替代方案，再进入后续阶段。

### Phase 2：同步原语、句柄与共享内存（M01–M03）

交付：
- 同步对象模块与跨进程测试：事件（自动/手动）、互斥体（含 abandoned）、信号量、可等待计时器、进程句柄等待。
- 句柄继承/`DuplicateHandle` 模块与测试；显式句柄列表验证。
- 页文件命名共享内存、文件映射、只读/写时复制视图、DACL/命名空间探针。
- 演示入口：`ipc_demo shared-memory`、`ipc_demo sync`（角色化）。

**验收**：所有 P0 测试在 Debug + Release 通过；共享内存 ≥1 MiB 跨进程读写一致；无句柄/临时对象泄漏；`Global\` 权限探针行为被准确记录。

### Phase 3：管道、邮件槽与 IOCP（M04、M05、M11）

交付：
- 匿名管道与子进程 stdio 重定向实验。
- 命名管道：字节/消息模式、多实例、重叠 I/O、本地化 DACL、客户端模拟尝试（按权限 SKIP）。
- 本地 Mailslot：消息边界、大小限制、句柄生命周期、读端等待。
- IOCP：完成端口 + 重叠命名管道、`PostQueuedCompletionStatus` 停止哨兵、跨进程共享完成端口句柄。
- 演示入口：`ipc_demo pipe`、`ipc_demo mailslot`、`ipc_demo iocp`。

**验收**：无挂死（所有阻塞点有超时/Job 清理）；消息边界与字节流行为分别验证；IOCP 完成包包含预期 `completion key`/`lpOverlapped`；子进程被可靠回收。

### Phase 4：套接字与 AF_UNIX（M06、M07）

交付：
- Winsock TCP/UDP 回环（IPv4/IPv6）；服务端临时端口握手机制；显式超时与关闭握手；可选 `WSADuplicateSocketW` 探测。
- AF_UNIX `SOCK_STREAM` 路径名通信；`SOCK_DGRAM`/`SOCK_SEQPACKET`/辅助数据能力探针；socket 文件清理。
- 演示入口：`ipc_demo tcp`、`ipc_demo udp`、`ipc_demo unix`。

**验收**：TCP/UDP/Unix 双进程测试通过；IPv6 不可用时 SKIP 并记录；端口不冲突、进程退出后 socket 文件已删除；AF_UNIX 探针结果与当前 Windows 26H2 行为一致并记录到 `RESULTS.md`。

### Phase 5：窗口消息、剪贴板与 DDE（M08、M09、M10）

交付：
- 消息窗口/消息泵测试：`PostMessage`、`SendMessageTimeout`、`WM_COPYDATA`、窗口发现、超时/不存在窗口处理；同桌面/Session 检查。
- 剪贴板：自定义格式读写、资源清理；`IPC_LAB_ALLOW_CLIPBOARD=1` 才运行；延迟渲染手动演示（P2）。
- DDE：DDEML 服务端/客户端最小连接/请求/断开；无桌面或初始化失败时 SKIP 并记录错误。
- 演示入口：`ipc_demo wm-copydata`、`ipc_demo clipboard --allow-clipboard`、`ipc_demo dde`。

**验收**：默认 CTest（未设置剪贴板环境变量）无 FAIL，剪贴板测试显示 SKIP；设置 `IPC_LAB_ALLOW_CLIPBOARD=1` 后剪贴板测试通过且清理自定义格式；消息/DDE 测试在交互式 Session 1 通过，非交互环境可 SKIP。

### Phase 6：RPC 与进程外 COM（M13、M14）

交付：
- MSRPC `ncalrpc` 完整接口：MIDL IDL、客户端/服务端、唯一端点、字符串/数组参数、错误码测试、服务停止清理；可选 `ncacn_np`/`ncacn_ip_tcp` 本机扩展测试。
- 进程外 COM LocalServer：IDL、C 实现 `IUnknown`/`IClassFactory`/接口方法、HKCU 注册、代理/存根（或备选封送方案）、客户端 `CoCreateInstance` 调用与清理。
- 演示入口：`ipc_demo rpc`、`ipc_demo com`。

**验收**：`ncalrpc` 客户端/服务端双进程调用通过，端点释放后可重跑；COM LocalServer 被 COM 激活并完成方法调用，退出后进程结束、HKCU 测试键已删除、`ipc_lab_com_proxy.dll` 注册可重复执行。若某子项受工具链限制无法实现，必须形成书面阻塞报告并在继续前向用户确认替代方案。

### Phase 7：文件系统/注册表交换、遗留与能力探针（M12、M15、M16）

交付：
- 文件系统交换：锁冲突、原子替换、目录变化通知（`ReadDirectoryChangesW`）与 `FindFirstChangeNotificationW` 对比。
- 注册表交换：HKCU 沙箱写入 + `RegNotifyChangeKeyValue` 唤醒。
- 探针：Network DDE、Remote Mailslots、AppContainer/包标识、MSMQ、Global 命名空间、Session/桌面信息。
- 演示入口与探针报告。

**验收**：文件/注册表双进程测试通过且清理干净；所有探针输出机器可读结果与人类可读说明，不因“已知不可用”判为测试失败，但记录实际错误码；`RESULTS.md` 形成完整矩阵。

### Phase 8：统一演示、测试加固与结果文档

交付：
- `apps/ipc_demo.c` 覆盖各机制的角色化演示；`win/README.md`（构建、运行、CTest 标签、剪贴板安全提示、管理员/会话说明）。
- `win/RESULTS.md`：环境快照、每机制实测表、测试命令与结果、已知限制、与调研文档的对应关系、待验证项。
- 运行 Debug + Release 全量 CTest，记录 PASS/SKIP/FAIL；静态检查纯 C/无第三方依赖；检查无残留（临时目录、命名管道、注册表键、子进程）。
- 若需要，按用户审核结果提交调研文档 D1–D7 修正（独立 commit）。

**验收**：第 4.4 节完成定义全部满足；在 `win` 分支提交完整可复现工程；向用户汇报最终结果与所有未闭环风险。

---

## 9. 测试、标签与验收矩阵

### 9.1 CTest 组织

- 每个模块一个测试可执行文件 + 一个或多个 `add_test`（可按子场景拆分）；推荐标签：
  - `ipc`：所有机制测试
  - `unit`：仅纯函数/格式/工具函数
  - `cross-process`：需要子进程的测试
  - `ui`：窗口消息/剪贴板/DDE，设置 `RUN_SERIAL TRUE`
  - `registry` / `com`：会写 HKCU 的实验，设置 `RUN_SERIAL TRUE` 避免互扰
  - `manual`：剪贴板延迟渲染等可能影响用户界面的演示
  - `legacy` / `probe`：已弃用机制/环境探测
- 每个测试设置 `TIMEOUT`（默认 60s；GUI/COM 120s）与 `SKIP_RETURN_CODE 77`；需要独占的测试 `RUN_SERIAL TRUE`。
- 默认运行：`ctest --test-dir build/win -C Debug --output-on-failure`；可按标签运行：`-L cross-process`、`-LE manual` 等。
- 剪贴板默认跳过：`test_clipboard_ipc` 内检查 `IPC_LAB_ALLOW_CLIPBOARD=1` 与交互桌面；未设置直接返回 77 并打印原因。

### 9.2 环境门控（自动 SKIP 规则）

| 条件 | 检测方法（计划） | 受影响测试/行为 |
|---|---|---|
| 无交互式窗口站/桌面 | `GetProcessWindowStation` / `GetThreadDesktop` / 创建消息窗口失败 | 窗口消息、剪贴板、DDE → SKIP 并记录错误码 |
| 剪贴板未开启开关 | `GetEnvironmentVariableW(L"IPC_LAB_ALLOW_CLIPBOARD", ...)` | 剪贴板测试 → SKIP（默认安全） |
| 非管理员无 `SeCreateGlobalPrivilege` | `OpenProcessToken` + `GetTokenInformation(TokenPrivileges)` 或直接创建失败 | `Global\` 探针记录预期失败；不 FAIL |
| 无 `SeImpersonatePrivilege` | 令牌特权查询；`ImpersonateNamedPipeClient` 返回权限错误 | 命名管道模拟子项 → SKIP/记录 |
| 无包标识 | `GetCurrentPackageFullName` 返回 `APPMODEL_ERROR_NO_PACKAGE`（15700） | AppContainer/App Service 探针 → SKIP 说明 |
| 无第二台主机/未启用远程 | 仅本地测试；远程探针不依赖成功 | 远程 RPC/远程 COM/远程管道不纳入测试 |
| IPv6 被禁用 | 创建/绑定 `::1` 失败 | TCP/UDP IPv6 → SKIP，IPv4 仍通过 |
| MSMQ 未安装 | 加载/注册表探测 | MSMQ → SKIP/说明 |

### 9.3 测试副作用边界

- 任何测试不得修改系统级配置：不启用 SMB1、不改防火墙、不调用 `CheckNetIsolation.exe`、不改系统环境变量、不写 `HKLM`、不注册全局服务。
- 仅可写：`HKCU\Software\IPCLab\...`、`%TEMP%\ipc-lab-...`、会话内命名对象、测试专用 COM HKCU 键；全部在 `finally`/cleanup 中回收。
- 剪贴板是唯一会影响用户桌面状态的测试，必须显式 opt-in 且文档首段警告。
- 若测试失败，保留简短诊断到标准输出；仍需尽力清理。可用 `IPC_LAB_KEEP_TEMP=1` 保留临时目录便于排障，并在下次运行前由脚本清理旧目录。

---

## 10. 风险、前置验证与回退方案

| 风险 | 影响 | 缓解/回退 |
|---|---|---|
| MIDL 生成代码在 MSVC C17 下存在 C++ 依赖/头文件问题 | RPC/COM 构建失败 | Phase 1 先用最小 IDL spike 验证；必要时调整 MIDL 参数/生成胶水；记录实际编译器输出；不引入 C++ |
| COM 代理/存根 DLL 在 HKCU 下注册/加载受限 | 进程外 COM 自定义接口无法封送 | Phase 1 验证 MIDL 代理/存根生成与 HKCU 注册；备选 `[oleautomation]`/`IDispatch` + `oleaut32` 标准封送；仍失败则汇报用户决定降级为“激活生命周期测试” |
| 非管理员/无特权导致部分测试不可执行 | 测试误报 FAIL | 统一权限预检 + `IPC_SKIP(77)` + `RESULTS.md` 记录原因和错误码；不通过提权/改策略绕过 |
| 消息/剪贴板/DDE 在锁屏、RDP 断连、非交互会话下不稳定 | 测试挂起或失败 | 测试前桌面探测；全部调用使用超时变体；`RUN_SERIAL`；失败可复现记录；默认不跑剪贴板 |
| 子进程/阻塞 I/O 造成测试挂死 | CI/本地卡住 | Job Object + `KILL_ON_JOB_CLOSE`、内部等待超时、CTest 级 `TIMEOUT`；所有 I/O 设定超时或取消（`CancelIoEx`） |
| 端口/命名对象冲突 | 并行测试抖动 | PID+随机/计数唯一名；TCP 端口 0；AF_UNIX 短唯一名；CTest 串行化 GUI/注册表/COM |
| 测试污染用户环境 | 影响系统/用户体验 | 只用 HKCU 沙箱与 `%TEMP%`；清理检查；剪贴板 opt-in；测试结束扫描残留 |
| 纯 C17 在 MSVC 缺少部分 C11 特性（如 `<threads.h>`/`stdatomic.h`） | 代码无法编译 | 不使用 C11 线程/原子库；统一使用 Win32 线程/同步/Interlocked API；Phase 1 验证 |
| Windows 更新/不同机器版本差异 | 结果不可比 | `RESULTS.md` 固定记录 OS build、SDK、编译器版本；对 26H2 特有行为用能力探针而不是硬编码假设 |

---

## 11. 对原调研文档的修改流程

1. 用户审核本计划第 3.2 节 D1–D7 条目并给出取舍。
2. 仅对已确认条目修改 `docs/Windows-IPC机制调研.md`；不擅自扩大修改范围。
3. 修改前再次核对官方 URL/页面内容；记录复核日期。
4. 在 `win` 分支单独提交文档修正 commit（例如 `docs: 修正 Windows IPC 调研引用与表述`），并在 `win/RESULTS.md` 记录已接受的修改编号。
5. 文档修正不混入代码提交，不影响 RPC/COM 等实现提交的可读性。

---

## 12. 待用户确认的问题（请审阅计划后答复）

1. **计划范围**：第 4/5 章的“实现并测试”范围是否合适？特别是：
   - DDE（DDEML）是否保留为 P1 实验（默认在当前桌面可用时运行）？
   - 进程外 COM 是否按“Phase 1 工具链验证 → Phase 6 完整实现”的方式推进？
   - 远程 Mailslots、Network DDE、AppContainer/UWP、MSMQ 仅做探针/说明是否接受？
2. **剪贴板测试策略**：默认不运行、设置 `IPC_LAB_ALLOW_CLIPBOARD=1` 才运行是否接受？是否需要改为手动演示而不纳入 CTest？
3. **文档 D1–D7**：是否同意按第 3.2 节修改 `docs/Windows-IPC机制调研.md`？特别请确认 D4（Mailslot 伪文件表述）与 D5（NtAlpcSendWaitReceivePort 内部符号标注）是否修改。
4. **构建/目录**：是否同意 CMake 顶层放在 `win/CMakeLists.txt`、构建目录使用根目录 `build/win/`？是否要求所有模块都必须有独立 `ipc_demo` 演示？
5. **确认方式**：计划确认后请以【正式开发】指令启动编码；在此之前只接受计划复审/修改/补充。

---

*本计划不包含任何实现代码。待用户确认或提出修改意见后，更新本文件并重新落盘；收到【正式开发】指令后才在 `win/` 下创建工程源码。*

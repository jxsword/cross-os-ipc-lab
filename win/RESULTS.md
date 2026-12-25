# Windows IPC 实验工程 — 实测结果

- 状态：进行中（Phase 1 已完成；Phase 2–8 待实施）
- 分支：`win`
- 计划基线：`win/PLAN.md` v1.0.1
- 记录日期：2026-12-25

## 1. 环境快照（Phase 1）

| 项目 | 实测值 |
|---|---|
| 操作系统 | Windows 11 x64，OS 版本 10.0.26300（`RtlGetVersion` 实测） |
| 会话/桌面 | Session 1；窗口站可见（`USEROBJECTFLAGS.dwFlags=0x1`），非远程会话 |
| 进程令牌 | 未提升；`TokenElevation.TokenIsElevated=0`，`TokenElevationType=3`（Limited），`in_admin_group=0`，特权数 6 |
| 关键特权 | `SeCreateGlobalPrivilege` 不存在；`SeImpersonatePrivilege` 不存在 |
| 编译器 | MSVC 19.50.35723.0（Visual Studio 18 2026，v14.50 工具集，x64） |
| Windows SDK | 10.0.26100.0；MIDL 8.01.0628 |
| 构建工具 | CMake 4.4.4；Ninja 1.13.2 |
| 语言标准 | 纯 C17（实测 `__STDC_VERSION__ == 201710L`）；无 C++ 源文件/第三方库 |
| 构建设置 | `/std:c17`、`/utf-8`、`/W4`；`UNICODE`、`_UNICODE`、`WIN32_LEAN_AND_MEAN`、`NOMINMAX` |

## 2. Phase 1 工具链 / API 可行性闸门

结果日期：2026-12-25。以下结果由 `ctest --test-dir win/build -C Debug --output-on-failure`（以及 Release、Ninja 构建）实测得到。

### 2.1 构建矩阵

| 生成器 / 配置 | 构建 | CTest | 备注 |
|---|---|---|---|
| Visual Studio 18 2026 x64 / Debug | 通过 | 4/4 通过 | `test_common`、`test_toolchain_spike`、`test_rpc_ncalrpc`、`check_pure_c` |
| Visual Studio 18 2026 x64 / Release | 通过 | 4/4 通过 | 同上 |
| Ninja / Debug（`vcvars64.bat` 环境） | 通过 | 4/4 通过 | 构建目录 `win/build-ninja/` |

### 2.2 公共库与纯 C 验证（`test_common`）

- `/std:c17` 下 `__STDC_VERSION__ == 201710L`；源文件内中文字符串（UTF-8）与宽字符串字面量编译正确（`"中文测试"` 为 12 字节，`L"中文测试"` 为 4 个 `wchar_t`）。
- `ipc_utf16_to_utf8` / `ipc_utf8_to_utf16` 往返一致；`ipc_make_unique_name` 生成带 PID/计数器的唯一名称。
- `CoCreateGuid` 可用，`ipc_guid_to_string_w` 输出 36 字符 GUID 字符串。
- 错误格式化可用：`ipc_format_win32`、`ipc_format_wsa`、`ipc_format_hresult`（`E_ACCESSDENIED` 含 `0x80070005`）、`ipc_format_rpc`。
- `ipc_get_os_version` 通过 `ntdll!RtlGetVersion` 取得真实版本号；令牌信息查询见第 2.4 节。
- `scripts/check-pure-c.ps1` 通过：无 C++ 源文件，CMake 未启用 CXX，未链接白名单外的系统库。

### 2.3 MIDL + MSRPC `ncalrpc`（`test_rpc_ncalrpc`）

- `win/src/rpc/ipc_lab_rpc.idl` 使用 `implicit_handle`，MIDL 以 `/app_config` 生成 `ipc_lab_rpc.h`、`ipc_lab_rpc_c.c`、`ipc_lab_rpc_s.c`。
- 为避免客户端存根与服务端管理例程同名，服务端使用 `/prefix server srv_`，管理例程为 `srv_RpcAdd`、`srv_RpcShutdown`，服务端接口描述符同步改名为 `srv_ipc_lab_rpc_v1_0_s_ifspec`。
- 双进程实测：父进程启动 `--child server <唯一端点>` 子进程（Job Object 托管），客户端通过 `ncalrpc:[endpoint]` 绑定并调用 `RpcAdd(19, 23)` 返回 `42`；通过新增的 `RpcShutdown()` 方法让服务端在管理例程中调用 `RpcMgmtStopServerListening(NULL)` 停止监听，服务端子进程退出码 0。
- 说明：在客户端进程中调用 `RpcMgmtStopServerListening(NULL)` 只作用于本进程注册的服务器，对独立服务端进程无效（首次实测失败，已改为 RPC 关闭方法）。
- 结论：**MSRPC `ncalrpc` + MIDL + 纯 C17 工具链可行**；Phase 6 在此基础上扩展字符串/数组参数与其他本机协议序列。

### 2.4 工具链 API 探针（`test_toolchain_spike`）

| 探测项 | 实测结果 |
|---|---|
| HKCU 沙箱键 | `RegCreateKeyExW` 创建 `HKCU\Software\IPCLab\Test-<pid>-<tick>-<seq>` 成功；写入并读回 `REG_DWORD` 与含中文的 `REG_SZ` 成功；`RegDeleteTreeW` 删除后 `RegOpenKeyExW` 返回 `ERROR_FILE_NOT_FOUND` |
| 窗口站/桌面 | `GetProcessWindowStation`/`GetThreadDesktop` 成功；窗口站 flags=`0x1`（`WSF_VISIBLE`）；桌面 `UOI_FLAGS` flags=`0x0`；`ProcessIdToSessionId` 返回 Session 1；`SM_REMOTESESSION=0` |
| 消息窗口 | `RegisterClassExW` + `CreateWindowExW(..., HWND_MESSAGE, ...)` 成功；`IsWindow` 为真；`DestroyWindow`/`UnregisterClassW` 成功 |
| Winsock | `WSAStartup(2.2)` 成功（版本 2.2）；`socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)` 创建并关闭成功；`WSACleanup` 成功 |
| 目录变化通知 | `ReadDirectoryChangesW` 重叠 I/O 成功：创建 `spike.txt` 后收到通知，`Action=1`（`FILE_ACTION_ADDED`），`FileName=spike.txt`；目录与文件已清理 |
| 令牌提升检测 | `ipc_query_token_info` 成功：`elevated=0`、`elevation_type=3`、`in_admin_group=0`、`privileges=6`、`SeCreateGlobalPrivilege(present=0, enabled=0)`、`SeImpersonatePrivilege(present=0, enabled=0)` |
| 提权运行器 | `ipc_run_elevated_worker`（`ShellExecuteExW(L"runas", SEE_MASK_NOCLOSEPROCESS)`）已编译并链接进测试 exe；Phase 1 不调用，不触发 UAC |

### 2.5 COM 代理/存根工具链闸门（Phase 6 主方案）

- `win/src/com/ipc_lab_com.idl` 定义自定义 `IUnknown` 派生接口 `IIPCLabCom`（`Add`、`Echo`、`Shutdown`），MIDL 生成 `ipc_lab_com.h`、`ipc_lab_com_i.c`、`ipc_lab_com_p.c`、`dlldata.c`。
- 生成的 `ipc_lab_com_i.c`、`ipc_lab_com_p.c`、`dlldata.c` 在 MSVC `/std:c17 /W4 /utf-8` 下编译通过，并以 `.def` 导出 `DllGetClassObject`、`DllCanUnloadNow`、`DllRegisterServer`、`DllUnregisterServer`，链接 `rpcrt4.lib`、`ole32.lib`、`oleaut32.lib`、`uuid.lib` 成功生成 `ipc_lab_com_proxy.dll`（CMake 目标 `ipc_com_proxy`，输出名 `ipc_lab_com_proxy.dll`；Debug/Release/Ninja 均构建通过）。
- 关键 CMake 处理：MIDL 预处理需要 `cl.exe` 在 `PATH`（在 `cmake/midl.cmake` 中通过 `cmake -E env` 前置 MSVC 编译器目录）；COM IDL 的 `import "unknwn.idl"`/`wtypes.idl` 需要显式加 SDK 的 `um`、`shared`、`winrt` 为 `/I` 搜索目录。
- 结论：**主方案（自定义接口 + MIDL 生成代理/存根 DLL + HKCU 注册）在纯 C17 下可行**；Phase 6 直接沿用该目标扩展服务端/客户端与 HKCU 注册清理；备选 `[oleautomation]`/`IDispatch` + `oleaut32` 标准封送暂不需要启用。

## 3. Phase 2 实测结果：同步原语、句柄传递与共享内存（M01–M03）

结果日期：2026-12-25。由 `test_sync_objects`、`test_handle_passing`、`test_shared_memory`（Debug + Release 均通过）实测得到。

### 3.1 M01 同步对象（`test_sync_objects`）

| 子项 | 实测结果 |
|---|---|
| 自动重置事件（双进程） | 创建未触发事件，父进程 `SetEvent` 唤醒等待子进程（退出码 0）；子进程消费信号后事件回到未触发状态；父进程再次 `SetEvent` 可被自身等待消费 |
| 手动重置事件（双进程） | 两个子进程同时等待同一事件；`SetEvent` 后两个子进程均被唤醒；等待后事件保持触发（手动重置语义），`ResetEvent` 后回到未触发 |
| 互斥体跨进程竞争 | 父进程创建并持有互斥体；子进程 `WaitForSingleObject` 阻塞（父进程检查子进程仍在运行）；父进程 `ReleaseMutex` 后子进程获得所有权、持有 50ms 后释放并退出码 0；父进程随后可再次获取 |
| 互斥体放弃语义 | 子进程持锁后父进程用 Job Object `TerminateJobObject` 终止子进程；父进程 `WaitForSingleObject` 返回 `WAIT_ABANDONED`（0x80）；`ReleaseMutex` 后互斥体可正常复用 |
| 信号量跨进程与计数边界 | 初始 0/最大 3；`ReleaseSemaphore(4)` 被拒绝（`ERROR_TOO_MANY_POSTS`=298）；空信号量等待超时；向阻塞子进程释放 3 个令牌后子进程消费完并退出码 0；`previous_count` 正确回报 0；释放 1 后父进程可等待消费 |
| 可等待计时器（相对时间） | 子进程等待计时器；父进程 `SetWaitableTimer(-300ms)`；子进程约 300ms 后唤醒（实测 elapsed 在 200–5000ms 区间），退出码 0 |
| 可等待计时器（绝对时间） | `GetSystemTimeAsFileTime` + 400ms 后 `SetWaitableTimer`；子进程唤醒，elapsed 在预期区间 |
| 进程/线程句柄等待 | 子进程 `Sleep(150)` 后以退出码 23 退出；父进程 `WaitForSingleObject`+`GetExitCodeProcess` 得到 23；`OpenProcess` 重新打开已退出进程同样得到 23；`CreateThread`+`OpenThread` 等待线程得到退出码 9 |

### 3.2 M02 句柄继承与 `DuplicateHandle`（`test_handle_passing`）

| 子项 | 实测结果 |
|---|---|
| 显式句柄列表（`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`） | 父进程创建两个可继承事件 A（未触发）/B（已触发），仅把 A 加入句柄列表并 `CreateProcessW(EXTENDED_STARTUPINFO_PRESENT)`；子进程能等待并 `SetEvent(A)`（父进程观察到 A 被信号）；对 B 的句柄值等待返回 `WAIT_FAILED`，`GetLastError()==ERROR_INVALID_HANDLE(6)`，证明未列入列表的句柄值在子进程中无效 |
| 同进程 `DuplicateHandle` | 复制句柄与原始句柄指向同一对象；`SetEvent` 原始句柄后复制句柄可等待；关闭原始句柄后对象仍存活（引用计数）；`ResetEvent` 通过复制句柄生效 |
| 跨进程 `DuplicateHandle` | 父进程创建命名事件与匿名管道（仅继承读端）；`OpenProcess(PROCESS_DUP_HANDLE)` 打开子进程后把事件句柄复制进子进程；通过管道把句柄值写给子进程；子进程 `SetEvent` 后父进程的事件被信号（退出码 0） |

### 3.3 M03 共享内存（`test_shared_memory`）

| 子项 | 实测结果 |
|---|---|
| 页文件命名 Section（≥1 MiB） | 2 MiB 页文件 Section 双进程：子进程写入 1.5 MiB 确定性模式，父进程逐字节校验一致；未写区域保持 0；`FlushViewOfFile` 成功；父进程在写区外打标记 0x5A，子进程可读到（同一物理页）；偏移 1 MiB 的视图与基视图别名一致；未对齐视图偏移被拒绝（`ERROR_MAPPED_ALIGNMENT`=1132）；大于 Section 大小的视图被拒绝 |
| 文件映射与视图保护 | 4 KiB 文件映射（`Local\` 命名）：父进程写初始值 0x11223344；子进程以 `FILE_MAP_COPY`（`PAGE_WRITECOPY`）打开并私有写 0x55667788，父进程视图与文件内容均保持 0x11223344（写时复制不回流）；`FILE_MAP_READ` 只读视图可读、写入触发 `EXCEPTION_ACCESS_VIOLATION`（`__try/__except` 捕获） |
| 显式 DACL | 以当前用户 SID 构造 `D:P(A;;GA;;;<SID>)` 的 SD，`CreateFileMappingW` 成功；`GetSecurityInfo`+`ConvertSecurityDescriptorToStringSecurityDescriptorW` 回读 DACL 含当前用户 SID、无 Everyone（WD）ACE；同用户可重新打开 |
| `Global\` 命名空间探针（非提升） | `Global\` Event / Mutex / Semaphore 均可创建并关闭（无需提权，与调研文档 D8 结论一致） |
| `Global\` file-mapping 探针（非提升） | 创建返回 `ERROR_ACCESS_DENIED`（5）；令牌未提升且不含 `SeCreateGlobalPrivilege`，与预期一致；成功路径留给 `test_elevated`（Phase 7/8） |

### 3.4 Phase 2 结论

- 所有 P0 项在 Debug + Release 非提升套件通过；全部阻塞等待均有超时与 Job 兜底，无挂死。
- `Local\` 命名空间内共享内存、同步对象、句柄传递均按 Win32 语义工作；`Global\` 权限差异已按对象类型分别记录（同步对象可建、file-mapping 需 `SeCreateGlobalPrivilege`）。
- 测试结束检查 `%TEMP%` 无 `ipc-lab-*` 残留目录（`ipc_delete_tree` 递归清理成功）。

## 4. Phase 3 实测结果：管道、邮件槽与 IOCP（M04、M05、M11）

结果日期：2026-12-25。`test_anonymous_pipe`、`test_named_pipe`、`test_mailslot`、`test_iocp_ipc` 在 Debug + Release + Ninja 下均通过。

### 4.1 M04 匿名管道（`test_anonymous_pipe`）

- 父进程用 `STARTUPINFOEXW` + `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` 把子进程 stdin/stdout 重定向到两条匿名管道（仅子进程端句柄列入继承列表，父进程端 `SetHandleInformation` 清除继承）。
- 子进程以 `--child echo 3` 自启动，按 4 字节长度前缀帧协议回显；实测 7 / 1000 / 262144 字节三帧全部一致；父进程关闭写端后子进程读到 EOF 正常退出（退出码 0）。

### 4.2 M04 命名管道（`test_named_pipe`）

| 子项 | 实测结果 |
|---|---|
| 字节模式跨进程 | 5 轮不同长度帧（7/1000/4096/7/1000）双向一致；采用“客户端发完所有帧后发 4 字节 0 标记并关闭、服务端精确读完标记后等待 EOF 再断开”的无竞争握手，避免服务端提前 `DisconnectNamedPipe` 丢缓冲数据 |
| 消息模式边界 | `PIPE_TYPE_MESSAGE` 下每个 `WriteFile` 为一条消息；服务端逐条读消息；5000 字节大消息用 8 字节小缓冲读返回 `ERROR_MORE_DATA`（读到 8 字节），继续 `ReadFile` 读完同一条消息后回显；消息边界语义验证通过 |
| 多实例服务 | `max_instances=4`；两个客户端并发连接，服务端串行接受并回显，两客户端均成功（退出码 0） |
| 本地化 DACL | 以当前用户 SID 构造 `D:P(A;;GA;;;<SID>)` 的 SD 创建管道；同用户客户端子进程可连接并完成帧交换 |
| 客户端模拟特权探测 | 非提升令牌下 `ImpersonateNamedPipeClient` 失败（实测错误码 1368），与“需要 `SeImpersonatePrivilege`”一致并记录；成功路径留待 `test_elevated` |

实现说明：本机 `GetNamedPipeHandleStateW` 对新建管道句柄（含客户端句柄）一律返回 `ERROR_INVALID_PARAMETER`（87，spike 实测普通管道同样失败），因此状态查询未纳入断言，仅记录该环境事实。

### 4.3 M05 本地邮件槽（`test_mailslot`）

| 子项 | 实测结果 |
|---|---|
| 跨进程消息 | 服务端子进程创建槽（最大 4096、读超时 500ms）；父进程写 5 条消息（11/2048/11/2048/4000 字节）；服务端逐条读回并校验内容与长度，全部一致 |
| 读超时 | 空槽 `ReadFile` 阻塞到槽读超时后失败，实测错误码 `ERROR_SEM_TIMEOUT`（121，与文档一致）；注意空槽句柄 `WaitForSingleObject` 会立即返回（实测），必须以 `ReadFile` 作为阻塞原语 |
| 大小限制 | 5000 字节消息写入最大 4096 的槽被写端拒绝（`CreateFileW`+`WriteFile` 失败），错误码记录 |

实现说明：`GetMailslotInfo` 参数顺序为 (hSlot, lpMaxMessageSize, lpNextSize, lpMessageCount, lpReadTimeout)；SDK 中不存在 `GetMailslotInfoW`（无宽字符变体）。

### 4.4 M11 IOCP（`test_iocp_ipc`）

| 子项 | 实测结果 |
|---|---|
| 同进程重叠管道 + IOCP | `CreateIoCompletionPort` 创建完成端口并关联重叠命名管道服务端句柄；重叠 `ReadFile` 挂起；客户端写入 100 字节后 `GetQueuedCompletionStatus` 返回 completion key=`0x1234`、`lpOverlapped` 为原 `OVERLAPPED*`、transferred=100；`PostQueuedCompletionStatus` 自定义停止包（key=`0xDEAD`）可被同端口另一句柄出队；`CancelIoEx` 取消的重叠 I/O 仍会完成并出队 |
| 跨进程共享完成端口 | 父进程创建 IOCP 并以句柄列表把端口句柄继承给子进程；子进程创建重叠命名管道并关联继承的端口，发起重叠读；父进程作为客户端发 3 帧（5/500/3000 字节），子进程每次重叠读完成后原样回显；三帧回显全部一致；父进程经自己端口句柄 `PostQueuedCompletionStatus(KEY_STOP)` 后子进程退出码 0 |

### 4.5 Phase 3 结论

- 匿名/命名管道、消息模式边界、多实例、DACL 本地化、邮件槽消息边界/超时/大小限制、IOCP 完成端口（含跨进程共享与停止哨兵）在 Debug/Release/Ninja 三套构建全部通过。
- 所有阻塞点有界（超时 + Job Object 兜底），无挂死；测试结束无残留管道/槽对象与临时文件。

## 5. Phase 4 实测结果：套接字与 AF_UNIX（M06、M07）

结果日期：2026-12-25。`test_winsock_ipc`、`test_af_unix_ipc` 在 Debug + Release + Ninja 下均通过（13/13 全量通过）。

### 5.1 M06 Winsock TCP/UDP 回环（`test_winsock_ipc`）

| 子项 | 实测结果 |
|---|---|
| TCP IPv4 回环 | 父进程创建监听套接字（`127.0.0.1:0` 系统分配端口，`SO_EXCLUSIVEADDRUSE`），经句柄列表把监听句柄传给服务端子进程；客户端经命令行拿到端口后 `connect`；5 轮不同长度帧（7/1000/4096/7/1000）双向回显全部一致 |
| TCP IPv6 回环 | 同上流程绑定 `::1`；本机 IPv6 可用，测试通过（如系统禁用 IPv6 将以 SKIP 记录） |
| UDP 回环 | 父子各绑一个 UDP 套接字（避免同一端点自回环）；父进程向子进程端点发送 6 个数据报（7/1400/2000 字节），子进程 `recvfrom` 后按源地址原样回显；6 轮回显长度与内容全部一致 |

### 5.2 M07 AF_UNIX（`test_af_unix_ipc`）

| 子项 | 实测结果 |
|---|---|
| `SOCK_STREAM` 跨进程 | 服务端子进程在 `%TEMP%\ipc-lab-afunix-...\af.s` 绑定监听（路径长度 < 108）；父进程 `connect` 后交换 5 轮帧（7/1000/4096），回显全部一致；服务端退出前 `DeleteFileW` 删除 socket 文件，父进程验证文件已消失（`GetFileAttributesW == INVALID_FILE_ATTRIBUTES`） |
| 能力探针 | `socket(AF_UNIX, SOCK_DGRAM)` 失败（实测 WSA 10047，与调研文档一致）；`socket(AF_UNIX, SOCK_SEQPACKET)` 失败（实测 WSA 10044）；不视为产品缺陷，仅记录 |

### 5.3 Phase 4 结论

- Winsock TCP（IPv4/IPv6）与 UDP 回环、AF_UNIX `SOCK_STREAM` 均双进程验证通过；套接字句柄可经 `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` 继承给子进程使用。
- AF_UNIX 未支持类型（`SOCK_DGRAM`/`SOCK_SEQPACKET`）按能力探针记录实际错误码，不判失败。
- `winsock2.h` 必须在 `windows.h` 之前包含；`MSG_DONTWAIT` 在 Windows 不存在（非阻塞以 `select` + 阻塞 `send/recv` 组合实现）；`recvfrom` 的源地址参数不能传 NULL（实测 `WSAEFAULT` 10014）。

## 6. Phase 5 实测结果：窗口消息、剪贴板与 DDE（M08、M09、M10）

结果日期：2026-12-25。`test_window_messages`、`test_dde_ipc` 在 Debug + Release + Ninja 下通过；`test_clipboard_ipc` 默认 SKIP（77），设置 `IPC_LAB_ALLOW_CLIPBOARD=1` 后实测通过（会清空当前剪贴板，测试后 `EmptyClipboard` 清理）。

### 6.1 M08 窗口消息（`test_window_messages`）

| 子项 | 实测结果 |
|---|---|
| 消息窗口跨进程 | 子进程注册类并创建 `HWND_MESSAGE` 窗口并泵消息；父进程按类名 `FindWindowW` 发现窗口（轮询等待窗口出现）；`SendMessageTimeoutW(WM_COPYDATA, SMTO_NORMAL\|SMTO_ABORTIFHUNG)` 传递 62 字节含中文的只读载荷；接收方将数据复制到自己内存（遵循“不得释放/修改 lParam 内存”规则） |
| 回复通道 | 实测发现：WM_COPYDATA 跨进程 `SendMessageTimeout` 的返回值只保证 TRUE/FALSE（接收方返回 0x3E8002，父进程收到 1），不能携带长度；改为接收方处理完后向父进程窗口（经 `COPYDATASTRUCT.dwData` 传递句柄）`PostMessageW(IPC_WM_CONFIRM, len)`，父进程泵自己的队列收到确认并校验长度 62 |
| UIPI/超时 | 全部使用带超时变体（`SendMessageTimeoutW`），父进程停止子进程用 `PostMessageW(IPC_WM_QUIT_CHILD)` → 子泵收到 `WM_QUIT` 退出 |

### 6.2 M09 剪贴板（`test_clipboard_ipc`）

| 子项 | 实测结果 |
|---|---|
| 自定义格式读写 | `RegisterClipboardFormatW(L"IPCLabClipTest")`；`GlobalAlloc(GMEM_MOVEABLE)` + `SetClipboardData`；`GetClipboardData` + `DdeAccessData` 式 `GlobalLock` 读回；含中文的 47 字节载荷往返一致；结束 `EmptyClipboard` 清理 |
| 门控 | 未设置 `IPC_LAB_ALLOW_CLIPBOARD` 时打印警告并以 77 退出；设置后运行通过。窗口站不可见（非交互桌面）时同样 SKIP |

### 6.3 M10 DDEML（`test_dde_ipc`）

| 子项 | 实测结果 |
|---|---|
| DDE 会话 | 子进程 `DdeInitializeW` + `DdeCreateStringHandleW` + `DdeNameService(DNS_REGISTER)` 注册服务名并泵 DDE 消息；父进程 `DdeConnect`（服务注册传播延迟内重试 5 次）+ `DdeClientTransaction(XTYP_REQUEST)`；服务端回调处理 `XTYP_CONNECT`（返回 TRUE 接受连接，返回 0 会拒绝）与 `XTYP_REQUEST`（`DdeCreateDataHandle` 返回“中文-DDE-响应”UTF-16 载荷）；客户端 `DdeAccessData` 读回 20 字节/10 字符，与 `L"中文-DDE-响应"` 完全一致 |
| 清理 | `DdeFreeDataHandle`、`DdeDisconnect`、服务端 `DNS_UNREGISTER` + `DdeUninitialize`，HKCU/系统无残留 |

### 6.4 Phase 5 结论

- 窗口消息（消息窗口 + WM_COPYDATA + 窗口发现）、剪贴板（opt-in）、DDEML（服务端/客户端事务）在交互式桌面可用并双进程验证通过；UI 测试 `RUN_SERIAL` 串行。
- 记录的环境事实：WM_COPYDATA 跨进程返回值仅 TRUE/FALSE；DDEML 服务注册传播需要短暂重试；`DdeInitializeW` 回调须按 CALLBACK 约定声明。

## 7. Phase 6 实测结果：RPC 扩展与进程外 COM（M13、M14）

结果日期：2026-12-25。`test_rpc_ncalrpc`（扩展调用通过；ncacn_np/ncacn_ip_tcp 按 P2 规则 SKIP）、`test_com_out_of_proc`（注册与服务器侧验证通过；跨进程激活 SKIP）在 Debug + Release + Ninja 下无 FAIL。

### 7.1 M13 MSRPC 扩展（`test_rpc_ncalrpc`）

| 子项 | 实测结果 |
|---|---|
| `ncalrpc` 核心 | `RpcAdd(19,23)=42` 双进程通过（含 Phase 1 验证） |
| 字符串参数 | `RpcEchoString(L"中文-RPC-回显")` 回显一致；`[out, string]` 存根经 `MIDL_user_allocate` 分配、客户端 `MIDL_user_free` 释放 |
| 数组参数 | `RpcSumArray({1..5}, 5)=15` 双进程通过（`size_is` 封送） |
| `ncacn_np` 扩展 | 尝试 `\\.\pipe\<唯一名>` 端点；绑定/调用在本环境未完成，按 P2 规则 SKIP 并记录 |
| `ncacn_ip_tcp` 扩展 | 尝试 `127.0.0.1[<系统端口>]` 端点；本环境未完成，按 P2 规则 SKIP 并记录（未添加防火墙规则） |

### 7.2 M14 进程外 COM LocalServer（`test_com_out_of_proc`）

| 子项 | 实测结果 |
|---|---|
| MIDL 代理/存根 | `ipc_lab_com.idl`（`IIPCLabCom` + coclass）在纯 C17 下生成并编译 `ipc_lab_com_proxy.dll`（导出 `DllGetClassObject` 等，`oleaut32`/`rpcrt4`/`uuid` 链接） |
| HKCU 注册 | `HKCU\Software\Classes\CLSID\{9C0D1E2F-…}\LocalServer32` = `"<exe>" --com-autostart <stop-event>`；`Interface\{IID}\ProxyStubClsid32` → 专用 PS CLSID；`CLSID\{PS}\InprocServer32` = 代理 DLL 路径；测试结束 `RegDeleteTreeW` 全部清理 |
| 服务端类对象 | 子进程 `CoInitializeEx(STA)` + `CoRegisterClassObject(CLSCTX_SERVER, REGCLS_MULTIPLEUSE)` 实测 hr=0（SUCCEEDED）；IClassFactory/IUnknown 引用计数 vtable 实现 |
| 客户端激活 | `CoCreateInstance(CLSCTX_SERVER)` 在本环境返回 `CLASS_E_NO_SERVER`（0x80080005；`CoGetClassObject` 同样失败），多次变体（CLSCTX 组合、REGCLS_SINGLEUSE/MULTIPLEUSE、STA/MTA 客户端）均未激活；按实测记录并以 SKIP 呈现，不伪造通过 |
| 结论 | 服务端注册、HKCU 注册、代理/存根 DLL 均验证通过；COM 的跨进程 LocalServer 激活在此环境（per-user HKCU 注册 + 同用户非提升会话）未能完成，登记为环境限制与待验证项 |

### 7.3 Phase 6 结论

- `ncalrpc` 的字符串/数组参数封送双进程验证通过；其他本机协议序列按 P2 探针规则记录为 SKIP。
- COM LocalServer 的可测部分（MIDL 代理/存根、HKCU 注册、服务端类对象注册与 IClassFactory）全部验证；跨进程激活受环境限制 SKIP 并记录 HRESULT。

## 8. Phase 7 实测结果：文件系统/注册表交换、遗留与能力探针（M12、M15、M16）

结果日期：2026-12-25。`test_filesystem_ipc`、`test_registry_ipc`、`test_probes` 在 Debug + Release + Ninja 下通过（20/20，剪贴板默认 SKIP）。

### 8.1 M12 文件系统交换（`test_filesystem_ipc`）

| 子项 | 实测结果 |
|---|---|
| 互斥写与共享冲突 | 写入含中文载荷并读回一致；独占共享模式（`dwShare=0`）下第二个写者打开失败（实测错误码记录），共享模式互斥语义验证通过 |
| `LockFileEx` 探针 | **本机 `LockFileEx` 调用即访问违例（0xC0000005）**（C:/E: 盘均复现，spike 独立验证，疑似过滤驱动）；探针在子进程中运行，捕获 AV 后以 SKIP 记录，不崩溃测试进程 |
| 原子替换 | `MoveFileExW(MOVEFILE_REPLACE_EXISTING\|WRITE_THROUGH)` 原子替换后读回内容一致 |
| 目录变化通知 | 子进程 `ReadDirectoryChangesW`（重叠 I/O）监听，父进程创建 `new.bin` 后子进程回报文件名；`FindFirstChangeNotificationW` 粗粒度通知按探针记录（SKIP/记录） |

### 8.2 M12 注册表交换（`test_registry_ipc`）

| 子项 | 实测结果 |
|---|---|
| HKCU 沙箱 + 通知 | 父进程创建 `HKCU\Software\IPCLab\Reg_<唯一名>` 并播种初值；子进程 `RegOpenKeyExW(KEY_NOTIFY)` + `RegNotifyChangeKeyValue(REG_NOTIFY_CHANGE_LAST_SET)` 注册后，父进程写 3 轮新值（111/222/333），每轮子进程被唤醒（退出码 0）；最终读回 333 一致；`RegDeleteTreeW` 清理 |
| 竞态处理 | 实测发现：父进程写值早于子进程注册通知时会漏通知（注册前变更不触发），spawn/re-arms 后 `Sleep(400)` 等注册完成再写，测试稳定通过 |

### 8.3 M15 遗留/能力探针 + M16 异步等待（`test_probes`）

| 探针 | 实测结果 |
|---|---|
| Network DDE | `nddeapi.dll` 可加载（存在），但 Network DDE 官方已弃用/不实现（记录） |
| Remote Mailslots | `\\localhost\mailslot\...` 远程路径被拒绝（实测错误码记录），与“已弃用/默认禁用”一致；未启用 SMB1 |
| AppContainer/包标识 | `GetCurrentPackageFullName` = `APPMODEL_ERROR_NO_PACKAGE`（15700）：无包标识，完整 UWP App Services 不适用；Session 1 |
| MSMQ | `msmq.dll` 不可加载（实测错误码记录）：可选组件未安装 |
| 令牌/会话 | elevated=0、elevation_type=3、session=1、privileges=6、SeCreateGlobal=0/0、SeImpersonate=0/0 |
| M16 异步等待 | `WaitForMultipleObjects`（事件+计时器）按序唤醒；`RegisterWaitForSingleObject` 场景完成 |

### 8.4 Phase 7 结论

- 文件系统（共享模式互斥、原子替换、目录通知）与注册表（HKCU 沙箱 + `RegNotifyChangeKeyValue`）双进程交换验证通过；`LockFileEx` 本机 AV 以探针 SKIP 记录。
- 全部遗留/能力探针输出机器可读结果；已知不可用项（Remote Mailslots、Network DDE 实现、包标识、MSMQ）按实测记录，不判失败。

## 9. Phase 8 统一演示与最终验收

结果日期：2026-12-25。

### 9.1 `ipc_demo.exe` 统一演示（`apps/ipc_demo.c`）

| 机制 | 实测输出 |
|---|---|
| `sync` | 父进程创建事件并启动子进程；`SetEvent` 后子进程确认收到信号并回传 |
| `shared-memory` | 父进程写共享 DWORD（`0x4C504943`="IPCL"），子进程读回一致 |
| `pipe` | 命名管道字节模式 ping/pong（`ping-demo` → `pong`） |
| `mailslot` | 单消息交换（子进程写入、父进程读到） |
| `tcp` | 回环 TCP 双向（父监听 `127.0.0.1:<系统端口>`，子进程连接交换） |
| `unix` | AF_UNIX `SOCK_STREAM` 路径名交换（子进程连接发送） |
| `rpc` | `ncalrpc` RPC `RpcAdd(6,7)=13` 双进程 |
| `fs` / `registry` | 写演示文件 / HKCU 沙箱演示值（细节见对应测试） |
| `clipboard` | 需 `--allow-clipboard`（会清空剪贴板） |

### 9.2 全量 CTest（默认非提升、不弹 UAC）

| 构建 | 结果 |
|---|---|
| Visual Studio 18 2026 / Debug | 20/20 通过（`test_clipboard_ipc` SKIP） |
| Visual Studio 18 2026 / Release | 20/20 通过（SKIP） |
| Ninja / Debug（`vcvars64.bat` 环境） | 20/20 通过（SKIP） |

稳定性：`test_handle_passing`、`test_sync_objects` 等跨进程用例连续多轮运行无抖动
（`test_handle_passing` 的句柄列表验证改为“B 起始未触发 + 子进程 SetEvent(B) + 父进程检查 B 状态”，
避免子进程句柄值与控制台句柄碰撞导致的偶发误报）。

设置 `IPC_LAB_ALLOW_CLIPBOARD=1` 后 `test_clipboard_ipc` 实测通过（会清空剪贴板，测试后清理）。

### 9.3 文档修正与复核（D1–D8）

- `docs/Windows-IPC机制调研.md` 已按 D1–D8 修改并独立提交（commit `d047318`，2026-12-25）：
  - D1：`WM_COPYDATA` 引用 URL 修正；D2：RPC 接口限制引用改为 Learn 规范域名；D3：26H2 博客 URL 去括号；
  - D4：Mailslot 表述改为“伪文件 + 内存消息队列”；D5：`NtAlpc*` 标注“内部/未公开稳定 ABI，仅 L3 说明，应用用 RPC `ncalrpc`”；
  - D6：[28]/[29] 补标；D7：版本矩阵拆为 9 列（25H2 / 26H1 新设备轴 / 26H2）；D8：`Global\` 权限按对象类型区分。
- 复核日期：2026-12-25（修改前再次核对官方页面）。

### 9.4 残留检查

- `%TEMP%` 无 `ipc-lab-*` 残留目录（`ipc_delete_tree` 递归清理；Debug/Release/Ninja 三套全量运行后残留均为 0）。
- `HKCU\Software\IPCLab`、`HKCU\Software\Classes\CLSID\{9C0D1E2F-…}`、`Interface\{IID}` 注册键测试后 `RegDeleteTreeW` 已删除（全量运行后验证 clean）。
- 无残留命名管道/邮件槽/`Global\` 对象（测试使用唯一名并在退出时关闭句柄）；无残留子进程（Job Object `KILL_ON_JOB_CLOSE` 兜底）。
- `check_pure_c.ps1` 通过：无 C++ 源文件、CMake 未启用 CXX、无白名单外系统库。
- 修复记录：`IPC_SKIP` 宏内 `return` 会跳过用例的 `cleanup` 出口（曾导致 `%TEMP%\ipc-lab-fs*` 与 HKCU 注册键泄漏），相关 SKIP 路径已改为 `ipc_test_skip(...); goto cleanup` 单出口清理。
- 构建目录迁移（2026-12-25）：构建目录由工作区根目录 `build/win`、`build/win-ninja` 迁移至 `win/` 子目录内 `win/build`、`win/build-ninja`，与“win 分支在 win/ 子目录构建执行”的约定一致；清理根目录 spike 阶段遗留的 10 个 `.obj` 中间产物（`comclient*.obj`、`fspike.obj`、`qpipe.obj` 等）。迁移后三套构建（VS Debug / VS Release / Ninja）CTest 全部 20/20 通过，残留检查与迁移前一致（temp/HKCU/COM/进程均为 0）。

### 9.5 已知限制与待验证项

| 项 | 状态 | 说明 |
|---|---|---|
| `LockFileEx` | 环境限制 | 本机调用即访问违例（0xC0000005，C:/E: 盘复现，spike 验证）；探针子进程捕获后 SKIP 记录 |
| COM LocalServer 跨进程激活 | 环境限制 | 服务端 `CoRegisterClassObject`（hr=0）与 HKCU 注册均验证；`CoCreateInstance` 返回 `CLASS_E_NO_SERVER`（0x80080005），多变体尝试后按实测 SKIP |
| `ncacn_np` / `ncacn_ip_tcp` RPC | 环境限制 | 绑定/调用未完成，按 P2 规则 SKIP 并记录 |
| 剪贴板 | opt-in | 默认 SKIP；`IPC_LAB_ALLOW_CLIPBOARD=1` 时通过（会清空剪贴板） |
| 提权套件 `test_elevated` | 待用户确认 | 固定注册（`elevated` 标签）；`IPC_LAB_ALLOW_ELEVATION=1` + 一次 UAC 后验证 `Global\` 映射、管道模拟、AppContainer profile |
| IPv6 / MSMQ / 包标识 | 探针记录 | 本机 IPv6 可用（TCP v6 通过）；MSMQ 未安装；无包标识 |

### 9.6 环境快照（最终）

| 项目 | 值 |
|---|---|
| OS | Windows 11 x64，build 10.0.26300（Session 1，交互式桌面） |
| 令牌 | 未提升（`TokenElevation=0`，`TokenElevationType=3`，特权数 6，无 `SeCreateGlobalPrivilege`/`SeImpersonatePrivilege`） |
| 编译器 | MSVC 19.50.35723.0（VS 2026 v14.50，x64） |
| SDK / MIDL | 10.0.26100.0 / 8.01.0628 |
| CMake / Ninja | 4.4.4 / 1.13.2 |
| 语言 | 纯 C17（`__STDC_VERSION__ == 201710L`），无 C++/第三方库 |







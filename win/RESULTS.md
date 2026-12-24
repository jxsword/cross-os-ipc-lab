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

结果日期：2026-12-25。以下结果由 `ctest --test-dir build/win -C Debug --output-on-failure`（以及 Release、Ninja 构建）实测得到。

### 2.1 构建矩阵

| 生成器 / 配置 | 构建 | CTest | 备注 |
|---|---|---|---|
| Visual Studio 18 2026 x64 / Debug | 通过 | 4/4 通过 | `test_common`、`test_toolchain_spike`、`test_rpc_ncalrpc`、`check_pure_c` |
| Visual Studio 18 2026 x64 / Release | 通过 | 4/4 通过 | 同上 |
| Ninja / Debug（`vcvars64.bat` 环境） | 通过 | 4/4 通过 | 构建目录 `build/win-ninja/` |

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

## 3. 后续阶段结果

Phase 2–8 实测结果将在各阶段完成后追加到本文件。

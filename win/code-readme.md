# Windows IPC 实验工程 — 代码阅读指南（`win/code-readme.md`）

本指南指导你从零开始，按依赖关系与复杂度递进，循序渐进地阅读、分析、理解
`win/` 工程的全部代码（纯 C17 + Win32 + MSRPC + COM，覆盖 M01–M17）。

> 阅读前请先构建工程（参考 `README.md`）：`cmake -S win -B win/build -G
> "Visual Studio 18 2026" -A x64 && cmake --build win/build --config Debug`。
> 指南中所有"运行验证"命令均假设构建产物在 `win/build/Debug/`。

---

## 阶段 0：全局地图

**目标**：理解工程定位、目标组织、目录布局与构建体系，建立"读代码前先看骨架"的地图。

### 前置条件
- 已通读 `win/ARCHITECTURE.md`（目录树 + 逐文件注释）。

### 阅读清单（按序）

1. `win/CMakeLists.txt`（顶层工程）
   - `project(... LANGUAGES C)`：纯 C17 工程，无 C++。
   - `set(CMAKE_C_STANDARD 17)` + `CMAKE_C_EXTENSIONS OFF`：严格 ISO C17。
   - `ipc_lab_add_test()` 函数（第 28–47 行）：**全工程测试注册的入口**——解析
     `TIMEOUT/LABELS/SOURCES/LIBS`，创建 exe、设置 `SKIP_RETURN_CODE 77`、
     `TIMEOUT`、`LABELS`、`RUN_SERIAL`。
   - `ipc_common` 静态库（第 52–64 行）：所有测试链接的公共库。
   - `include(cmake/sync.cmake)` 等 8 个机制模块的 include 顺序 = Phase 顺序。
   - `IPC_LAB_GENERATED_DIR`：MIDL 生成代码目录（在 `win/build/generated/`）。
2. `win/cmake/sync.cmake`（一个典型 cmake 模块，约 31 行）
   - 模式：`add_library(ipc_sync STATIC src/ipc/xxx.c)` + 每个测试一个
     `ipc_lab_add_test(test_xxx ... LIBS ipc_sync)`。
   - 其余 `cmake/*.cmake` 同构（pipes/sockets/ui/fs/rpc/com/demo）。
3. `win/include/ipc_lab/common.h` + `win/src/common/common.c`（先扫一眼即可，阶段 1 细读）

### 边读边答

- 一个机制静态库 + 一个测试 exe 如何配对？`ipc_lab_add_test` 替我们做了什么？
- `SKIP_RETURN_CODE 77` 的含义？（纯跳过退出码 77，CTest 显示 Skipped 而非 Failed）
- MIDL 生成代码放在哪里？为什么不进源码树？

### 验证命令

```powershell
ctest --test-dir win/build -C Debug -N          # 列出全部 20 个已注册测试与标签
cmake --build win/build --target ipc_sync        # 单独构建 M01–M03 静态库
```

### 阶段小结
- 全工程 = 1 个公共库 + 15 个机制静态库（含 rpc/com）+ 19 个测试 exe + 1 个演示 exe。
- 每个机制遵循同一四件套：`.h`（API）→ `.c`（实现）→ `test_*.c`（验证）→ `.cmake`（注册）。

---

## 阶段 1：公共库（地基）

**目标**：掌握测试框架与夹具——所有测试 exe 都链接 `ipc_common`，这是理解后续一切测试的钥匙。

### 前置条件
- 阶段 0 完成；建议已构建 Debug。

### 阅读清单（按序）

1. `win/include/ipc_lab/common.h` + `win/src/common/common.c`
   - `ipc_out`：重定向时输出 UTF-8，附加到控制台时 `WriteConsoleW`（避免乱码）。
   - `ipc_utf16_to_utf8` / `ipc_utf8_to_utf16`：全工程字符串互转的唯一入口。
   - `ipc_make_unique_name`：生成 `IPCLab_<tag>_<pid>_<tick>_<seq>` 唯一名——
     **所有命名对象（事件/管道/邮件槽/映射）都靠它避免跨次运行冲突**。
   - `ipc_get_os_version`：`ntdll!RtlGetVersion` 取得真实 OS build（不受清单欺骗）。
2. `win/include/ipc_lab/error.h` + `win/src/common/error.c`
   - `ipc_format_win32` / `ipc_format_wsa` / `ipc_format_hresult`：把错误码翻译成
     可读文本（`FormatMessageW`），测试输出 `[FAIL]` 时附带错误描述。
3. `win/include/ipc_lab/test.h` + `win/src/common/test.c`（**核心**）
   - `IPC_ASSERT(cond)`：断言失败打印 `[FAIL] file:line: cond`，计数并返回 0，
     使 `if (!IPC_ASSERT(...)) goto cleanup;` 可用。
   - `IPC_ASSERT_WIN32`：失败时自动捕获 `GetLastError()`。
   - `IPC_SKIP(reason)`：跳过本用例（**注意：宏内 `return` 会跳过 cleanup**——
     涉及清理的用例必须改用 `ipc_test_skip(...); goto cleanup;`，见
     `test_filesystem_ipc.c` 的修复记录）。
   - `ipc_test_format`：线程安全的格式化缓冲（8 槽环形，避免多进程输出交错）。
   - 退出码约定：全通过 0；纯跳过 77；任一失败 1（`ipc_test_finish` 汇总）。
4. `win/include/ipc_lab/harness.h` + `win/src/common/harness.c`（**核心**）
   - `ipc_child_spawn(exe, args, inherit_handles, ...)`：子进程启动器。
     exe 传 NULL = 启动自己（`--child` 双进程模式的基础）；句柄列表经
     `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` 显式继承。
   - `ipc_child_process`：子进程句柄 + **Job Object（`KILL_ON_JOB_CLOSE`）**——
     父进程崩溃时子进程自动被杀，测试不会留孤儿进程。
   - `ipc_child_wait`：有限超时等待；超时自动终止 Job。
   - `ipc_create_temp_dir` / `ipc_delete_tree`：`%TEMP%\ipc-lab-<tag>_...` 唯一临时
     目录与递归清理。

### 边读边答

- 为什么每个测试 exe 都要链接 `ipc_common`？如果去掉 Job Object 会怎样？
- `IPC_SKIP` 宏的 `return` 陷阱在什么场景会泄漏资源？正确写法是什么？
- `ipc_test_format` 的环形缓冲解决了什么问题？

### 验证命令

```powershell
win\build\Debug\test_common.exe                 # 输出 [PASS] 序列，退出码 0
win\build\Debug\test_toolchain_spike.exe       # 环境探针（窗口站/令牌/目录通知）
```

### 阶段小结
- 测试框架三件套：断言（test.c）+ 子进程夹具（harness.c）+ 输出（common.c）。
- 约定：**`err_out` 错误模式**（API 返回 NULL/FALSE + `*err_out = GetLastError()`）、
  **`goto cleanup` 单出口**、**有限超时**、**唯一命名**、**Job 兜底**。

---

## 阶段 2：第一个机制端到端（M01 同步原语）

**目标**：用最简单的机制建立"读一个机制"的完整心智模型，后续机制按此模式迁移。

### 前置条件
- 阶段 1 完成。

### 阅读清单（按序）

1. `win/include/ipc_lab/sync_objects.h`（38 行，薄封装）
   - 命名内核对象 API：`ipc_event_create/open/signal/reset`、`ipc_mutex_*`、
     `ipc_semaphore_*`、`ipc_timer_*`（可等待计时器）、`ipc_wait`。
   - 观察 API 约定：`name` 可 NULL（匿名）或 `Local\`/`Global\` 前缀；
     失败返回 NULL/FALSE 并写 `*err_out`。
2. `win/src/ipc/sync_objects.c`（实现）
   - 每个函数 = 一行 Win32 调用 + 错误捕获。观察 `ipc_event_create` 如何
     处理 `CreateEventExW` 失败、`ipc_wait` 如何统一 `WaitForSingleObject`。
3. `win/tests/test_sync_objects.c`（**双进程测试范式**）
   - 文件头注释说明模式：同一 exe 以 `--child <role> <args>` 自启动 waiter/holder 侧。
   - `child_event_waiter`：子进程角色函数——打开命名事件、有限超时等待、
     **以退出码汇报结果**（0=收到信号、10=打开失败、11=超时、12=等待错误）。
   - 父进程用例：创建事件 → `ipc_child_spawn` 启动自己 → 信号量/互斥验证 →
     `ipc_child_wait` 收集退出码 → `IPC_ASSERT` 判定 → `goto cleanup` 清理。
4. `win/cmake/sync.cmake`（第 12–17 行：test_sync_objects 注册）

### 边读边答

- 子进程如何"汇报"结果？为什么用退出码而不是管道回传？
- 父进程如何保证子进程一定退出？（Job Object + 超时终止）
- `ipc_timer_set_absolute` 的 `due_filetime_100ns` 参数为什么用 ULONGLONG？

### 验证命令

```powershell
win\build\Debug\test_sync_objects.exe          # 期望 [SUMMARY] cases=N checks=N passed=N failed=0
```

### 阶段小结（**迁移模板**）
读任何一个机制时按此四步：
1. `.h` 看 API 约定（命名、err_out、返回值）；
2. `.c` 看薄封装如何映射 Win32；
3. `test_*.c` 看 `--child` 角色函数 + 退出码协议 + `goto cleanup`；
4. `.cmake` 看注册与标签。

---

## 阶段 3：机制矩阵迁移（M02–M12）

**目标**：用阶段 2 的模板快速通读其余机制，按组推进，每组跑一次验证。

> 每个机制仍走四件套；下表给出每组的**差异点**（与 M01 相比值得注意的地方）。

| 序 | 机制 | 文件 | 差异点 / 阅读重点 |
|---|---|---|---|
| M02 | 句柄传递 | `handle_passing.h/.c`、`test_handle_passing.c` | `DuplicateHandle` 跨进程复制；`PROC_THREAD_ATTRIBUTE_HANDLE_LIST` 显式继承列表；继承标志验证 |
| M03 | 共享内存 | `shared_memory.h/.c`、`test_shared_memory.c` | 页文件/文件映射两种 backed 模式；DACL 安全描述符；`Global\` 前缀权限对照探针（非提升令牌创建 `Global\` 应失败） |
| M04a | 匿名管道 | `anonymous_pipe.h/.c`、`test_anonymous_pipe.c` | `CreatePipe` + `STARTF_USESTDHANDLES` 重定向子进程 stdin/stdout |
| M04b | 命名管道 | `named_pipe.h/.c`、`test_named_pipe.c` | 字节/消息模式（`PIPE_TYPE_MESSAGE` + `ReadFile` 消息边界）；多实例 `WaitForMultipleObjects`；`ImpersonateNamedPipeClient` 模拟探针 |
| M05 | 邮件槽 | `mailslot.h/.c`、`test_mailslot.c` | `CreateMailslot` 消息大小限制与超时；写端 `\\.\mailslot\` 广播语义 |
| M06 | Winsock | `winsock_ipc.h/.c`、`test_winsock_ipc.c` | TCP 回环 IPv4/IPv6；UDP 报文边界；端口选择避免冲突 |
| M07 | AF_UNIX | `af_unix_ipc.h/.c`、`test_af_unix_ipc.c` | `socket(AF_UNIX)` stream；DGRAM/SEQPACKET 能力探针（SKIP 记录环境差异） |
| M08 | 窗口消息 | `window_messages.h/.c`、`test_window_messages.c` | `HWND_MESSAGE` 消息窗口（无 UI 线程）；`WM_COPYDATA` 封送；`SendMessageTimeout` 超时；窗口发现枚举 |
| M09 | 剪贴板 | `clipboard_ipc.h/.c`、`test_clipboard_ipc.c` | 自定义格式注册；`IPC_LAB_ALLOW_CLIPBOARD=1` 开关（会清空剪贴板，默认 SKIP 77） |
| M10 | DDEML | `dde_ipc.h/.c`、`test_dde_ipc.c` | DDEML 初始化/连接/请求/断开回调模型；桌面缺失时 SKIP |
| M11 | IOCP | `iocp_ipc.h/.c`、`test_iocp_ipc.c` | `CreateIoCompletionPort` 完成端口；**跨进程共享完成端口**（句柄继承 + 同一端口句柄）；重叠管道读 |
| M12a | 文件交换 | `filesystem_ipc.h/.c`、`test_filesystem_ipc.c` | `LockFileEx` 字节锁（**本机 AV 探针 SKIP**，见 RESULTS.md）；`ReplaceFile` 原子替换；`ReadDirectoryChangesW` 目录通知 |
| M12b | 注册表 | `registry_ipc.h/.c`、`test_registry_ipc.c` | 仅 `HKCU\Software\IPCLab\...`；`RegNotifyChangeKeyValue` 异步通知等待 |

### 建议节奏
每组 20–40 分钟：先扫 `.h`（API 数量少），再读 `.c` 一个代表性函数，然后
跑测试对照输出，最后扫一遍 `test_*.c` 的角色函数清单即可。

### 验证命令（每组跑一次）

```powershell
win\build\Debug\test_handle_passing.exe
win\build\Debug\test_shared_memory.exe
win\build\Debug\test_anonymous_pipe.exe
win\build\Debug\test_named_pipe.exe
win\build\Debug\test_mailslot.exe
win\build\Debug\test_winsock_ipc.exe
win\build\Debug\test_af_unix_ipc.exe
win\build\Debug\test_window_messages.exe
win\build\Debug\test_clipboard_ipc.exe      # 无开关时 SKIP 77
win\build\Debug\test_dde_ipc.exe
win\build\Debug\test_iocp_ipc.exe
win\build\Debug\test_filesystem_ipc.exe
win\build\Debug\test_registry_ipc.exe
```

### 阶段小结
- 除 M06–M07（套接字）与 M08–M10（UI）外，所有机制都复用阶段 2 的
  "命名对象 + `--child` + 退出码"范式。
- 环境限制项（LockFileEx AV、剪贴板 opt-in、COM 激活）都在测试里以
  `ipc_test_skip(...); goto cleanup` 显式记录——这是"不伪造通过"的代码体现。

---

## 阶段 4：RPC 与 COM（最复杂）

**目标**：理解 MIDL 生成代码与手写代码如何协作——全工程唯一涉及代码生成的机制。

### 前置条件
- 阶段 3 完成；已构建（MIDL 产物在 `win/build/generated/`）。

### 阅读清单（按序）

1. `win/src/rpc/ipc_lab_rpc.idl`（RPC 接口定义）
   - `implicit_handle`：端点由字符串参数指定（`ncalrpc:[endpoint]`）。
   - 接口方法：`RpcAdd`/`RpcConcat`（字符串）/`RpcArray`（数组）/`RpcShutdown`
     （服务端停止监听）。
   - 注意 `/prefix server srv_`：MIDL 给服务端符号加前缀，避免客户端/服务端
     同名符号冲突（见 `cmake/midl.cmake` 与 RESULTS.md 2.3 节）。
2. MIDL 生成产物（构建目录，**只读对照，不修改**）
   - `win/build/generated/rpc/ipc_lab_rpc.h`：接口声明与宏。
   - `ipc_lab_rpc_c.c`：客户端存根（`RpcAdd` → 网络封送）。
   - `ipc_lab_rpc_s.c`：服务端存根 + `srv_` 前缀管理例程。
   - 阅读法：对照 IDL 看每个方法如何生成 `ifspec` 分发。
3. `win/src/rpc/rpc_client.c` + `win/src/rpc/rpc_server.c`
   - 客户端：`rpc_string_binding_begin`/`ncalrpc` 端点解析 → 绑定 → 调用 → 退出。
   - 服务端：`RpcServerUseProtseqEp` 注册端点 → `RpcServerListen` → 存根分发
     → `RpcMgmtStopServerListening`（由 `RpcShutdown` 方法触发）。
4. `win/src/com/ipc_lab_com.idl`（COM 接口）
   - `[oleautomation]` 接口 + `IClassFactory`；HKCU 注册的固定 CLSID/IID
     （见 `com_guids.c`）。
5. `win/src/com/com_guids.c`：固定 GUID 字符串与 HKCU 注册/清理辅助
   （`HKCU\Software\Classes\CLSID\{...}\LocalServer32`、`Interface\{IID}`）。
6. `win/src/com/com_server.c`：`CoRegisterClassObject` + `--com-autostart` 模式
   （测试自动拉起服务端进程）；`com_client.c`：`CoCreateInstance` 调用与
   注册表验证。
7. `win/src/com/ipc_lab_com_proxy.def` + `win/build/generated/com/`
   （`ipc_lab_com_p.c`/`dlldata.c`）：MIDL 代理/存根 DLL 的导出与注册
   （`ProxyStubClsid32`）。

### 边读边答

- IDL 一个方法如何从 `.idl` 变成客户端存根与服务端分发两条路径？
- `ncalrpc` 端点字符串 `ncalrpc:[IPCLab_...]` 的含义？
- COM LocalServer 为什么只注册 HKCU？`CoRegisterClassObject` 与
  `CoCreateInstance` 各在什么进程执行？
- RESULTS.md 记录的 `CLASS_E_NO_SERVER`（0x80080005）说明服务端哪一环
  受环境限制？（服务端注册与代理 DLL 已验证，激活环节 SKIP）

### 验证命令

```powershell
win\build\Debug\test_rpc_ncalrpc.exe        # ncalrpc 双进程调用
win\build\Debug\test_com_out_of_proc.exe    # HKCU 注册验证（激活 SKIP 记录）
```

### 阶段小结
- RPC/COM = IDL（契约）+ MIDL 生成（封送）+ 手写胶水（生命周期）。
- 生成代码只进构建目录；读懂 IDL 即可反推生成产物结构。

---

## 阶段 5：演示程序与收尾

**目标**：理解统一演示入口如何复用机制库，以及全工程合规性如何被自动检查。

### 前置条件
- 阶段 2–4 完成（理解至少 2 个机制库即可看懂分发逻辑）。

### 阅读清单（按序）

1. `win/apps/ipc_demo.c`（统一演示入口）
   - 命令行：`ipc_demo <mechanism> [--role parent|child] [--allow-clipboard]`。
   - 分发结构：`--mechanism` 选择子机制（sync/pipe/tcp/rpc/fs/...），
     `--role child` 进入子进程角色（与测试的 `--child` 协议一致）。
   - 观察：每个机制的 parent 分支如何 spawn 自己 + 唯一名，child 分支如何
     汇报——**与 `test_*.c` 完全同构**，只是输出更口语化。
2. `win/cmake/demo.cmake`：单一 `ipc_demo.exe` 目标（链接全部机制库）。
3. `win/scripts/check-pure-c.ps1`（合规扫描）
   - 扫描 `win/` 下无 `.cpp/.cc/.cxx/.hpp/.hh`；CMake 无 CXX；链接目标无
     白名单外第三方库。这是"纯 C17"约束的自动化执行点。

### 边读边答

- `ipc_demo` 与 `test_*.exe` 如何共享机制库？为什么不合并成一个 exe？
- `check-pure-c.ps1` 检查哪三类违规？它如何被 CTest 注册（顶层 CMakeLists 第 154 行）？

### 验证命令

```powershell
win\build\Debug\ipc_demo.exe sync
win\build\Debug\ipc_demo.exe pipe
win\build\Debug\ipc_demo.exe tcp
win\build\Debug\ipc_demo.exe rpc
win\build\Debug\ipc_demo.exe fs
win\build\Debug\ipc_demo.exe registry
powershell -ExecutionPolicy Bypass -File win\scripts\check-pure-c.ps1
```

### 阶段小结
- 演示程序 = 机制库的"可运行文档"，与测试共享同一套双进程协议。
- 全工程合规性由 `check-pure-c.ps1` 自动守护。

---

## 附录 A：全工程一致的编码约定

| 约定 | 说明 |
|---|---|
| `err_out` 错误模式 | API 返回 NULL/FALSE/0 并写 `*err_out = GetLastError()`；调用方先判返回值再读 err |
| `goto cleanup` 单出口 | 每个用例一个 cleanup 标签，句柄/目录/注册表/子进程集中释放；失败路径也走 cleanup |
| `--child <role>` 双进程 | 同一 exe 自启动子进程；子进程以退出码汇报结果（0 成功 / 非 0 各类失败码） |
| Job Object 兜底 | `ipc_child_spawn` 把子进程放进 `KILL_ON_JOB_CLOSE` Job，父进程退出即回收 |
| 有限超时 | 所有阻塞等待都有超时（默认 5s，CTest TIMEOUT 60/120s 兜底） |
| 唯一命名 | `ipc_make_unique_name` 生成 `IPCLab_<tag>_<pid>_<tick>_<seq>`，避免跨运行冲突 |
| 退出码 0/77/1 | 全通过 0；纯跳过 77（CTest `SKIP_RETURN_CODE 77`）；任一失败 1 |
| 宽字符输出 | `ipc_out` 统一 UTF-8/控制台宽字符混合输出，避免代码页乱码 |
| 只写 HKCU / %TEMP% | 注册表仅 `HKCU\Software\IPCLab\...` 与 `HKCU\Software\Classes\CLSID\{测试专用}`；临时文件在 `%TEMP%\ipc-lab-*` |
| 环境限制显式 SKIP | `LockFileEx` AV、COM 激活失败、剪贴板 opt-in 等一律 `ipc_test_skip(...); goto cleanup`，不伪造通过 |

## 附录 B：MIDL 生成文件阅读指南

1. 先读 `.idl`：接口方法、参数类型、`[string]`/`[size_is]`/`implicit_handle` 属性。
2. `*_c.c`（客户端存根）：每个方法一个 extern 入口 → `NdrClientCall` 封送。
3. `*_s.c`（服务端存根）：`ifspec` 表 + 分发函数；`/prefix` 的 `srv_` 前缀符号在此。
4. COM 的 `*_p.c`（代理）+ `*_ps.c`（存根）+ `dlldata.c`：编为
   `ipc_lab_com_proxy.dll`，经 HKCU `ProxyStubClsid32` 注册。
5. 阅读法：**从 IDL 出发对照生成代码的分发表**，不要从生成代码反推 IDL。

## 附录 C：运行验证矩阵

| 测试 | 无 UAC 直接跑 | 环境变量开关 |
|---|---|---|
| 全部 19 个测试 exe | ✅（剪贴板除外） | — |
| `test_clipboard_ipc` | SKIP 77 | `IPC_LAB_ALLOW_CLIPBOARD=1`（会清空剪贴板） |
| `test_elevated`（M17，未创建） | — | `IPC_LAB_ALLOW_ELEVATION=1` + 一次 UAC（套件待补） |
| `check_pure_c` | ✅ | — |

全量验证：`ctest --test-dir win/build -C Debug --output-on-failure`
（期望 20/20，剪贴板与提权按开关 SKIP）。

---

## 建议总时长

- 阶段 0–1（骨架 + 公共库）：约 1.5 小时。
- 阶段 2（M01 端到端）：约 1 小时。
- 阶段 3（M02–M12 迁移）：每组 20–40 分钟，全组约 4–5 小时。
- 阶段 4（RPC/COM）：约 1.5 小时。
- 阶段 5（演示 + 收尾）：约 30 分钟。

总计约 8–10 小时可通读全部代码；其中 80% 的机制（M01–M12）共享同一范式，
读透 M01 后其余可按需查阅。

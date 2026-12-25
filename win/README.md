# Windows IPC 实验工程（`win/` 分支）

纯 C17 + CMake + MSVC（Visual Studio 2026 / v14.50）实现的 Windows IPC 机制实验工程，
配套调研文档 `docs/Windows-IPC机制调研.md` 与实施规划 `win/PLAN.md`。
每个机制独立测试可执行文件（同一 exe 以 `--child <role>` 自启动双进程测试），
统一演示程序 `ipc_demo.exe`（`apps/ipc_demo.c`，按 `--mechanism` 选择）。

## 环境要求

- Windows 10/11 x64（当前实测：Windows 11 26300，Session 1）
- Visual Studio 2026（v14.50 工具集）或兼容 MSVC；CMake ≥ 3.25（实测 4.4.4）
- Windows SDK 10.0.26100.0（提供 `midl.exe`）
- 默认构建不需要管理员权限、不弹 UAC

## 构建

```powershell
# 主推：Visual Studio 18 2026 生成器（Debug）
cmake -S win -B win/build -G "Visual Studio 18 2026" -A x64
cmake --build win/build --config Debug

# Release
cmake --build win/build --config Release

# 备选：Ninja（需在开发者命令行环境）
call D:\VS2026\VC\Auxiliary\Build\vcvars64.bat
cmake -S win -B win/build-ninja -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build win/build-ninja
```

MIDL 生成的存根/代理代码全部落在构建目录 `win/build/generated/`，不污染源码树。

## 测试

```powershell
# 默认（非提升、不弹 UAC；剪贴板测试与提权套件按开关跳过）
ctest --test-dir win/build -C Debug --output-on-failure

# 剪贴板（会清空当前用户剪贴板，需显式确认）
$env:IPC_LAB_ALLOW_CLIPBOARD='1'; ctest --test-dir win/build -C Debug -R test_clipboard_ipc; Remove-Item Env:\IPC_LAB_ALLOW_CLIPBOARD

# 提权套件（会弹一次 UAC；仅 Global\ file-mapping、命名管道模拟、AppContainer profile）
$env:IPC_LAB_ALLOW_ELEVATION='1'; ctest --test-dir win/build -C Debug -L elevated --output-on-failure; Remove-Item Env:\IPC_LAB_ALLOW_ELEVATION
```

### 标签

| 标签 | 含义 |
|---|---|
| `ipc` | 所有机制测试 |
| `unit` | 纯函数/格式化/工具 |
| `cross-process` | 需要子进程的测试 |
| `ui` | 窗口消息/剪贴板/DDE（`RUN_SERIAL`） |
| `registry` / `com` | 写 HKCU 的实验（`RUN_SERIAL`） |
| `manual` | 剪贴板延迟渲染等可能影响桌面的演示 |
| `legacy` / `probe` | 已弃用机制/环境探测 |
| `elevated` | `test_elevated` 提权专项（开关控制，默认 SKIP 77） |

退出码约定：全通过 0；纯跳过 77（CTest `SKIP_RETURN_CODE 77`）；任一失败 1。
混合 pass+skip 返回 0 并在摘要列出 skip。

## 演示

```powershell
win\build\Debug\ipc_demo.exe sync
win\build\Debug\ipc_demo.exe shared-memory
win\build\Debug\ipc_demo.exe pipe
win\build\Debug\ipc_demo.exe mailslot
win\build\Debug\ipc_demo.exe tcp
win\build\Debug\ipc_demo.exe unix
win\build\Debug\ipc_demo.exe rpc
win\build\Debug\ipc_demo.exe fs
win\build\Debug\ipc_demo.exe registry
win\build\Debug\ipc_demo.exe clipboard --allow-clipboard   # 会清空剪贴板
```

## 覆盖矩阵（M01–M17）

见 `win/RESULTS.md` 的实测结果表。模块与文件对应：

| 模块 | 机制 | 测试 | 演示 |
|---|---|---|---|
| M01 | 事件/互斥/信号量/可等待计时器/句柄等待 | `test_sync_objects` | `sync` |
| M02 | 句柄继承/`DuplicateHandle` | `test_handle_passing` | — |
| M03 | 页文件/文件映射、写时复制、DACL/`Global\` 探针 | `test_shared_memory` | `shared-memory` |
| M04 | 匿名/命名管道（字节/消息/多实例/DACL/模拟探针） | `test_anonymous_pipe`、`test_named_pipe` | `pipe` |
| M05 | 本地邮件槽（边界/超时/大小限制） | `test_mailslot` | `mailslot` |
| M06 | Winsock TCP/UDP 回环（IPv4/IPv6） | `test_winsock_ipc` | `tcp` |
| M07 | AF_UNIX `SOCK_STREAM` + 能力探针 | `test_af_unix_ipc` | `unix` |
| M08 | 消息窗口/`WM_COPYDATA`/窗口发现 | `test_window_messages` | `wm-copydata` |
| M09 | 剪贴板（自定义格式，opt-in） | `test_clipboard_ipc` | `clipboard --allow-clipboard` |
| M10 | DDEML 连接/请求/断开 | `test_dde_ipc` | `dde` |
| M11 | IOCP + 重叠管道（含跨进程共享端口） | `test_iocp_ipc` | `iocp` |
| M12 | 文件锁/原子替换/目录通知；HKCU + `RegNotifyChangeKeyValue` | `test_filesystem_ipc`、`test_registry_ipc` | `fs`、`registry` |
| M13 | MSRPC `ncalrpc`（字符串/数组）+ 协议序列扩展 | `test_rpc_ncalrpc` | `rpc` |
| M14 | 进程外 COM LocalServer（HKCU 注册 + MIDL 代理/存根） | `test_com_out_of_proc` | `com` |
| M15 | Network DDE / Remote Mailslots / AppContainer / MSMQ 探针 | `test_probes` | — |
| M16 | 多对象等待/线程池等待辅助 | `test_probes` | — |
| M17 | 提权专项（`Global\` 映射、管道模拟、AppContainer profile） | `test_elevated`（`elevated` 标签） | — |

## 注意事项

- **剪贴板测试会清空当前用户剪贴板**：仅 `IPC_LAB_ALLOW_CLIPBOARD=1` 时运行；测试用私有格式并清理。
- **提权套件会弹一次 UAC**：仅 `IPC_LAB_ALLOW_ELEVATION=1` 时运行；范围严格限定于计划白名单，不写 HKLM、不装服务、不改防火墙。
- 窗口消息/DDE/剪贴板需要交互式桌面（Session 1）；非交互环境会 SKIP。
- 测试只写 `HKCU\Software\IPCLab\...`、`%TEMP%\ipc-lab-...` 与会话内命名对象，结束全部清理。
- 已知环境限制（详见 `RESULTS.md`）：本机 `LockFileEx` 调用即访问违例（探针 SKIP）；COM 跨进程 LocalServer 激活返回 `CLASS_E_NO_SERVER`（可测部分已验证，激活 SKIP）。

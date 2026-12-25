# Windows IPC 实验工程 — 架构清单（`win/`）

纯 C17 + CMake + MSVC 实现的 Windows IPC 机制实验工程（M01–M17）。
构建目录位于 `win/` 子目录内：`win/build`（VS 18 2026，Debug/Release）与
`win/build-ninja`（Ninja，Debug）；构建产物被根 `.gitignore` 忽略，不入库。

## 目录树

```text
win/
├── CMakeLists.txt              # 顶层 CMake：project LANGUAGES C；include 各 cmake 模块；
│                               #   定义 ipc_lab_add_test()（注册测试 exe + 标签 + TIMEOUT +
│                               #   SKIP_RETURN_CODE 77）；链接系统库白名单
├── CMakePresets.json           # CMake Presets：vs-debug/vs-release（binaryDir=win/build）、
│                               #   build/release/test 预设，固化 Debug/Release 两套配置
├── PLAN.md                     # 实施规划 v1.0.2：M01–M17 验证矩阵、Phase 0–8、DoD、
│                               #   构建目录约定（win/ 子目录内）、已确认决策记录
├── README.md                   # 构建/运行/CTest 标签/演示命令/注意事项（面向使用者）
├── RESULTS.md                  # 实测结果：环境快照、Phase 1–8 各机制实测表、
│                               #   D1–D8 文档修正登记、残留检查、已知限制
│
├── apps/                       # 演示程序（不参与测试注册）
│   └── ipc_demo.c              #   统一演示入口：--mechanism sync|shared-memory|pipe|
│                               #   mailslot|tcp|unix|rpc|fs|registry|clipboard；
│                               #   --child <role> 自启动双进程场景
│
├── cmake/                      # CMake 模块（按机制分组，目标组织：静态库 + 测试 exe）
│   ├── compiler_checks.cmake   #   纯 C17 闸门：__STDC_VERSION__==201710L、/std:c17、
│   │                           #   UNICODE/_UNICODE/WIN32_LEAN_AND_MEAN/NOMINMAX、拒绝 CXX
│   ├── midl.cmake              #   MIDL 规则封装：生成 *_c.c/*_s.c（/client /server /
│   │                           #   /prefix）、COM 代理/存根（*_p.c/*_ps.c/dlldata.c）
│   ├── sync.cmake              #   M01–M03：sync_objects / handle_passing /
│   │                           #   shared_memory 库 + test_sync_objects /
│   │                           #   test_handle_passing / test_shared_memory
│   ├── pipes.cmake             #   M04/M05/M11：anonymous_pipe / named_pipe / mailslot /
│   │                           #   iocp_ipc 库 + 四个对应测试
│   ├── sockets.cmake           #   M06/M07：winsock_ipc / af_unix_ipc 库 +
│   │                           #   test_winsock_ipc / test_af_unix_ipc
│   ├── ui.cmake                #   M08/M09/M10：window_messages / clipboard_ipc /
│   │                           #   dde_ipc 库 + 三个对应测试（RUN_SERIAL）
│   ├── fs.cmake                #   M12：filesystem_ipc / registry_ipc 库 +
│   │                           #   test_filesystem_ipc / test_registry_ipc（RUN_SERIAL）
│   ├── rpc.cmake               #   M13：rpc 库（rpc_client/rpc_server + MIDL 产物）+
│   │                           #   test_rpc_ncalrpc
│   ├── com.cmake               #   M14：com 库（com_server/com_client/com_guids）+
│   │                           #   MIDL 代理 DLL ipc_lab_com_proxy.dll +
│   │                           #   test_com_out_of_proc
│   └── demo.cmake              #   ipc_demo.exe 目标（与测试共享机制静态库）
│
├── include/ipc_lab/            # 对外头文件（每机制一对 .h；测试与演示共用）
│   ├── common.h                #   UTF-8↔UTF-16 转换、唯一名生成、GUID、OS 版本
│   ├── error.h                 #   Win32/WSA/HRESULT/RPC 错误码格式化（FormatMessageW）
│   ├── harness.h               #   测试夹具：临时目录树、命名对象、Job Object、
│   │                           #   子进程 spawn/等待、递归清理
│   ├── test.h                  #   断言/跳过/摘要框架：IPC_ASSERT、IPC_SKIP、
│   │                           #   ipc_test_skip（goto cleanup 单出口约定）
│   ├── elevation.h             #   提权基础设施：令牌查询、提升检测、runas 运行器
│   │                           #   （M17 test_elevated 复用；当前套件未创建）
│   ├── sync_objects.h          #   M01 事件/互斥/信号量/可等待计时器/多对象等待
│   ├── handle_passing.h        #   M02 句柄继承/DuplicateHandle/继承标志验证
│   ├── shared_memory.h         #   M03 页文件/文件映射、写时复制、DACL、Global\ 探针
│   ├── anonymous_pipe.h        #   M04 匿名管道（stdin/stdout 重定向 + 句柄继承）
│   ├── named_pipe.h            #   M04 命名管道：字节/消息模式、多实例、DACL、
│   │                           #   ImpersonateNamedPipeClient 探针
│   ├── mailslot.h              #   M05 本地邮件槽：消息边界、超时、大小限制
│   ├── winsock_ipc.h           #   M06 TCP/UDP 回环（IPv4/IPv6）、端口复用
│   ├── af_unix_ipc.h           #   M07 AF_UNIX SOCK_STREAM + DGRAM/SEQPACKET 能力探针
│   ├── window_messages.h       #   M08 消息窗口、WM_COPYDATA、窗口发现、超时处理
│   ├── clipboard_ipc.h         #   M09 剪贴板：自定义格式、延迟渲染（opt-in）
│   ├── dde_ipc.h               #   M10 DDEML：连接/请求/断开（P2 受限项探针）
│   ├── iocp_ipc.h              #   M11 IOCP：完成端口、跨进程共享端口、重叠管道
│   ├── filesystem_ipc.h        #   M12 文件锁、原子替换、目录变化通知
│   ├── registry_ipc.h          #   M12 HKCU 注册表交换 + RegNotifyChangeKeyValue
│   ├── rpc_ipc.h               #   M13 MSRPC ncalrpc 客户端/服务端接口
│   ├── com_ipc.h               #   M14 COM LocalServer：IClassFactory/HKCU 注册
│   └── probes.h                #   M15/M16：Network DDE、Remote Mailslots、
│                                #   AppContainer、MSMQ 探针；多对象等待/线程池等待
│
├── scripts/
│   └── check-pure-c.ps1        # 纯 C 合规扫描：无 .cpp/.cc/.cxx/.hpp/.hh 源、
│                               #   CMake 未启用 CXX、链接目标无白名单外第三方库
│
├── src/
│   ├── common/                 # 公共库 libipc_lab_common（无机制依赖，被全部目标链接）
│   │   ├── common.c            #   common.h 实现
│   │   ├── error.c             #   error.h 实现（FormatMessageW 封装）
│   │   ├── harness.c           #   harness.h 实现（临时目录/Job/子进程/清理）
│   │   ├── test.c              #   test.h 实现（断言输出/退出码 0/77/1）
│   │   └── elevation.c         #   elevation.h 实现（令牌/runas/结果文件交接）
│   │
│   ├── ipc/                    # 机制实现（每机制一个静态库，与 include/ipc_lab/*.h 对应）
│   │   ├── sync_objects.c      #   M01
│   │   ├── handle_passing.c    #   M02
│   │   ├── shared_memory.c     #   M03
│   │   ├── anonymous_pipe.c    #   M04
│   │   ├── named_pipe.c        #   M04
│   │   ├── mailslot.c          #   M05
│   │   ├── winsock_ipc.c       #   M06
│   │   ├── af_unix_ipc.c       #   M07
│   │   ├── window_messages.c   #   M08
│   │   ├── clipboard_ipc.c     #   M09
│   │   ├── dde_ipc.c           #   M10
│   │   ├── iocp_ipc.c          #   M11
│   │   ├── filesystem_ipc.c    #   M12
│   │   ├── registry_ipc.c      #   M12
│   │   └── probes.c            #   M15/M16
│   │
│   ├── rpc/                    # M13 MSRPC（ncalrpc）
│   │   ├── ipc_lab_rpc.idl     #   IDL：implicit_handle + RpcAdd/RpcConcat/RpcArray/
│   │   │                       #   RpcShutdown 接口（/prefix server srv_ 避免符号冲突）
│   │   ├── rpc_client.c        #   客户端：端点绑定、调用、ncalrpc 串解析
│   │   └── rpc_server.c        #   服务端：监听、存根分发、RpcMgmtStopServerListening
│   │
│   └── com/                    # M14 进程外 COM LocalServer
│       ├── ipc_lab_com.idl     #   IDL：IClassFactory + IPCLabCom 接口（oleautomation）
│       ├── com_guids.c         #   固定 CLSID/IID/ProxyClsid 字符串与注册辅助
│       ├── com_server.c        #   服务端：CoRegisterClassObject、HKCU 注册/清理、
│       │                       #   --com-autostart 自动化模式
│       ├── com_client.c        #   客户端：CoCreateInstance、接口调用、注册验证
│       └── ipc_lab_com_proxy.def  # MIDL 代理 DLL 导出定义（ipc_lab_com_proxy.dll）
│
└── tests/                      # 每机制独立测试 exe（--child <role> 自启动双进程）
    ├── test_common.c           # Phase 1：UTF/唯一名/GUID/错误格式化/OS 版本
    ├── test_toolchain_spike.c  # Phase 1：HKCU/窗口站/消息窗口/Winsock/目录通知/令牌探针
    ├── test_sync_objects.c     # M01：事件/互斥/信号量/计时器跨进程同步
    ├── test_handle_passing.c   # M02：继承 + DuplicateHandle 跨进程
    ├── test_shared_memory.c    # M03：映射读写 + Global\ 权限对照探针
    ├── test_anonymous_pipe.c   # M04：匿名管道数据流 + 句柄继承
    ├── test_named_pipe.c       # M04：字节/消息/多实例/DACL/模拟探针
    ├── test_mailslot.c         # M05：消息边界/超时/大小限制
    ├── test_winsock_ipc.c      # M06：TCP IPv4/IPv6 + UDP 回环
    ├── test_af_unix_ipc.c      # M07：AF_UNIX stream + DGRAM/SEQPACKET 探针
    ├── test_window_messages.c  # M08：消息窗口/WM_COPYDATA/窗口发现/超时
    ├── test_clipboard_ipc.c    # M09：自定义格式（IPC_LAB_ALLOW_CLIPBOARD=1 才运行）
    ├── test_dde_ipc.c          # M10：DDEML 连接/请求/断开
    ├── test_iocp_ipc.c         # M11：IOCP + 重叠管道 + 跨进程共享端口
    ├── test_filesystem_ipc.c   # M12：文件锁探针（LockFileEx AV 环境限制）、
    │                           #   原子替换、目录通知
    ├── test_registry_ipc.c     # M12：HKCU 注册表交换 + RegNotify 等待
    ├── test_rpc_ncalrpc.c      # M13：ncalrpc 双进程调用 + 字符串/数组扩展
    ├── test_com_out_of_proc.c  # M14：HKCU 注册 + CoRegisterClassObject 验证；
    │                           #   CoCreateInstance 激活受环境限制按实测 SKIP
    └── test_probes.c           # M15/M16：Network DDE/Remote Mailslot/AppContainer/
                                #   MSMQ 探针；多对象等待/线程池等待
```

## 说明

- **构建产物（gitignored）**：`win/build/`（VS 生成器：`Debug/`、`Release/`、
  `generated/`（MIDL 产物）、`ipc_lab_com_proxy.dll` 等）与 `win/build-ninja/`（Ninja）。
  MIDL 生成代码只进构建目录，不污染源码树。
- **目标组织**：`src/common` 编为 `libipc_lab_common`；`src/ipc` 每机制一个静态库；
  `src/rpc`、`src/com` 各一个库；`tests/` 每文件一个测试 exe；`apps/` 单一 `ipc_demo.exe`。
- **测试约定**：同一 exe 以 `--child <role>` 自启动完成双进程场景；Job Object
  `KILL_ON_JOB_CLOSE` 兜底子进程；断言失败 1 / 纯跳过 77 / 全通过 0（CTest
  `SKIP_RETURN_CODE 77`）；每个用例 `goto cleanup` 单出口清理。
- **M17 `test_elevated.c`**：计划中固定注册（`elevated` 标签）的提权套件，
  基础设施（`elevation.h/c` 的 runas 运行器）已就绪，套件本体按用户决定暂未创建；
  创建后应加入 `tests/` 并在 `cmake/`（或顶层）注册为 `elevated` 标签、默认 SKIP 77。

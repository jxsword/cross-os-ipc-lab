# macOS 分支实施规划（cross-os-ipc-lab）

- 版本：v1.1-final（经规划会话 3 轮复审修订）
- 制定日期：2026-12-25（Asia/Shanghai）
- 性质：**自包含执行蓝图**——不依赖任何历史会话；新会话仅需本文件即可执行
- 配套调研档：`docs/macOS-IPC机制调研.md`（本文件 §3 为其问题清单，修订须待用户批复）

## 1. 背景与目标

仓库按根 README 约定：三个 git 分支分别研究三大系统 IPC 实现；源码为**纯 C（C17）+ CMake**，禁止 C++ 与第三方 IPC 库（仅标准 C 库 + 系统 API/系统框架）；单元测试框架为纯 C（可自建轻量库）；编译器 macOS 默认 **clang**；各分支在同名子目录开发。

时点快照（2026-12-25）：`main=7d6e38d`、`win=6777027`、`ubuntu=af32594`，**macos 分支不存在**（本地与 origin 均无）。执行前先 `git branch -av` 复核；若 macos 分支已被创建，则改为核对它与 main 的关系（落后则 rebase onto main）。

目标：基于当前 main 创建 macos 分支，在 `macos/` 子目录实现调研档全部可落地的 macOS IPC 机制；本地无 macOS，一切编译/测试通过 GitHub 托管 **macos-26**（arm64, Tahoe）runner 的 Actions 迭代。

已确认决策：**两期推进**（S1 核心全量 / S2 受限试探）；调研文档修订**提交到 macos 分支**；CI 为 **push+PR+dispatch 双 job**（Release + sanitizer）。

## 2. 环境与已核验事实（含依据）

1. **CI 文件位置**：GitHub 官方文档明示 *"Workflows are defined in the `.github/workflows` directory in a repository"*。`macos/` 子目录下的 YAML 不会被识别为 workflow → CI 文件必须放**仓库根目录** `.github/workflows/macos-ipc.yml`，随 macos 分支提交。
2. **runner**：`macos-26` 存在，**arm64（macOS 26 Tahoe）**；`macos-26-intel/large` 为 x64；`macos-latest` = macos-26 arm64。CMake 预装（CI 首步打印版本，缺失则 `brew install cmake`）。
3. **fork 不继承任意 Mach port right**（子进程获新 `ipc_space`；仅 host/task-self/bootstrap 等特殊端口以 send right 形式继承）——决定 M01 测试形态（来源：Apple 开发者论坛 DTS 及 XNU 行为核验）。
4. **CFMessagePort 具名注册在 macOS 无需 launchd plist**（官方文档确认；iOS 7+ 才禁用）——M03 可直接 fork/spawn 跨进程测试。
5. **XPC 客户端校验 API 版本**：`xpc_connection_set_peer_code_signing_requirement` = macOS **12.0+**（官方页面可达）；`NSXPCConnection setCodeSigningRequirement:` = **13.0+**；`xpc_connection_set_peer_requirement` / `xpc_peer_requirement_t` 官方页面可达，26.0+ 标注以 CI 的 SDK 探针定稿。
6. **XPC 跨进程端点传递官方模式**（Apple DTS）：匿名 listener → `xpc_endpoint_create` → 经既有连接传递 endpoint。
7. macOS **未实现 POSIX 消息队列**（无 `<mqueue.h>`/`mq_open`）；`sem_init` 不支持（ENOSYS），仅 `sem_open`（已标 deprecated）可用。
8. macOS 无 `SO_PEERCRED`（Linux/FreeBSD 专属）；身份用 `getsockopt(SOL_LOCAL, LOCAL_PEERCRED, struct xucred)` 或 `LOCAL_PEEREID`（`struct unpcbid`）。

## 3. 调研文档问题清单（待用户逐条批复后才修改 `docs/macOS-IPC机制调研.md`；修订提交 macos 分支）

| # | 位置 | 问题 | 建议修正 | 证据级别 |
|---|---|---|---|---|
| 1 | §1 机制表"POSIX mq / sem / pthread 共享｜现行但极少用"；§6 表 | macOS 从未实现 POSIX 消息队列（无 `<mqueue.h>`、无 `mq_open`）；未命名信号量 `sem_init` 不支持（ENOSYS），仅 `sem_open`（已标 deprecated） | 该行状态改 ○（不可用），拆分说明 | S+C |
| 2 | §6 表 AF_UNIX 行"SO_PEERCRED（PID/UID，可复用）" | macOS 无 SO_PEERCRED；用 LOCAL_PEERCRED（`struct xucred`，`cr_pid` 需较新系统）或 LOCAL_PEEREID | 改写 | S（探针复核） |
| 3 | §2 首段"fileproc 把两者统一到同一进程描述符表，mach_port_t 可被 poll/select 观察" | port right 存于任务 `ipc_space`/`ipc_entry`，与 BSD fd 表两套结构；mach_port_t 不能 poll/select；kqueue 观察走 `EVFILT_MACHPORT`（§6 自身正确） | 删除该表述，改为"双栈并存，转换需显式 API（fileport SPI）" | A |
| 4 | §2.1 表"Miguel/dead-name 通知" | 笔误 | 改 `MACH_NOTIFY_DEAD_NAME` | 编辑性 |
| 5 | §2.1 表"port 名猜测（受 seqno 缓解）" | 防猜测来自名字中世代号（generation number）位；seqno 是消息序号 | 改写 | A |
| 6 | §4.1 表"完全异步……无用户态阻塞式 API" | 存在公开同步 API `xpc_connection_send_message_with_reply_sync` | 改为"以异步为主，另有同步变体（不建议主线程使用）" | S |
| 7 | §9.1 表"继承 NeXTSTEP Mach/ORBit 风格 DO" | ORBit 是 GNOME 的 CORBA ORB，与 NeXT DO 无关；DO 是 NeXT 自有、基于 Mach port 的技术 | 删 ORBit | A/C |
| 8 | §7 时间线"10.5 前后……XPC 路线开始被官方推荐" | XPC 10.7 才引入 | 改为"10.5/10.6 沙箱与 GCD 奠基 → 10.7 XPC 引入" | S |
| 9 | §3 表"空闲（默认约 60s 无连接）回收" | 60s 非官方明示数值 | 改"内部策略，非官方明示固定值" | 保守 |
| 10 | §5 表"沙箱下需 com.apple.distributed_notifications 例外" | 应为 mach-lookup 服务名 `com.apple.distributed_notifications@1v3` 等 | 微调 | B |
| 11 | G-M-L3-01、G-M-L3-04"关键标注要素："为空（图预算表对应两行亦空） | 内容缺失 | 补齐 | 编辑性 |
| 12 | "正文正文示意""正式调研正式调研正文"等重复词 | 重复词 | 删重 | 编辑性 |
| 13 | §2.1 表"send 超限……返回 MACH_SEND_TIMED_OUT/MACH_SEND_WOULD_BLOCK" | 满队列非阻塞发送错误码疑应为 `MACH_SEND_Q_FULL`；`MACH_SEND_WOULD_BLOCK` 存在性存疑 | 以 SDK 头文件（`mach/error.h`）核验后修正 | C（探针定夺） |

**补充建议（非错误）**：[3][7] 对应官方页现已可达，"待验证"可升级为 S；§4.1/§8 可补 `xpc_connection_set_peer_entitlement_exists/matches_value/platform_identity/team_identity_requirement`；§2 建议增补"fork 不继承任意 port right，仅特殊端口以 send right 继承"工程要点；[6] lightweight requirement（14.4+）与 `xpc_connection_get_audit_token` 声明位置（public/private 头）以 CI SDK 探针定稿；"27 Golden Gate 27.3.1"等版本号为环境时点信息，不核验、不阻塞，CI 记录 `sw_vers` 实测值。

## 4. 分支操作与目录规划

```bash
git switch -c macos main
git push -u origin macos          # 首个提交包含 macos/PLAN.md 与 CI 文件
```

```
macos/
├── CMakeLists.txt / CMakePresets.json   # presets: clang-debug/clang-release，binaryDir=${sourceDir}/build → macos/build
├── PLAN.md                              # 本文件，随骨架首个提交入库
├── cmake/                               # compiler_checks.cmake、mach.cmake、xpc.cmake、cf.cmake、bsd.cmake、kqueue.cmake、advance.cmake、demo.cmake
├── include/ipc_lab/                     # common.h、error.h、test.h、harness.h、probes.h + 每机制一个头
├── src/common/                          # common.c、error.c、test.c、harness.c → ipc_common STATIC
├── src/ipc/                             # mach_port.c、xpc_service.c、cf_message_port.c、cf_notify.c、pipe_fifo.c、af_unix_ipc.c、sysv_shm.c、posix_shm.c、kqueue_ipc.c、probes.c
├── src/advance/                         # （S2）mig/、fileport.c、apple_events.c、pasteboard.c
├── apps/ipc_demo.c                      # 统一演示（对齐 win/ubuntu 的 ipc_demo）
├── tests/                               # test_<mechanism>.c + test_toolchain_spike.c + test_common.c + test_probes.c + check_pure_c 用例
├── scripts/                             # check-pure-c.sh、run-all.sh、probe-sdk-apis.sh
└── README.md / ARCHITECTURE.md / RESULTS.md / code-readme.md（收尾期补）
```

- launchd plist 由测试运行时在 `mkdtemp` 临时目录生成（`MachServices`/`ProgramArguments` 指向 helper 绝对路径），**不提交 plist 文件**。
- 全部注册名（launchd 服务名、CFMessagePort 名、FIFO/shm 路径）用**唯一名 = 前缀 + pid + 时间戳**防冲突；跨测试共享命名空间的用例可加 `RUN_SERIAL`。
- 命名约定（继承 win 分支）：目标/库 `ipc_<module>`、函数 `ipc_<module>_<action>`、头 guard `IPC_LAB_<NAME>_H`、每个头含 `#ifdef __cplusplus #error "pure C17"`；提交信息 `feat(macos)/build(macos)/test(macos)/docs(macos): …`。

## 5. 机制实现范围与分期

### S1（全部可在 headless runner 验证）

| 编号 | 机制（对应调研档） | 核心 API | 测试形态 | CI 风险 |
|---|---|---|---|---|
| M01 | Mach port / mach_msg（§2） | `mach_port_allocate`、`mach_msg` 内联 + OOL data + OOL ports、send-once、`MACH_NOTIFY_DEAD_NAME`、qlimit/超时/背压 | **单进程多线程**（全语义）；跨进程 send-right 传递用例排在 M02 之后复用 launchd harness；可选探索用例：fork 前 `TASK_BOOTSTRAP_PORT` 换位传递（skip 守卫，标注非推荐用法） | 低 |
| M02 | XPC C API + launchd（§3/§4） | `xpc_connection_create_mach_service`、dictionary/reply、`xpc_fd_create`、endpoint 传递、连接失效重连、peer requirement API（12.0+）调用级验证；plist 运行时生成 + `launchctl bootstrap gui/$(id -u)`（回退：sudo 系统域 LaunchDaemon；再不行 `IPC_SKIP(77)`） | 父进程 + launchd 拉起的 helper | 中 |
| M03 | CFMessagePort / CFMachPort（§5） | `CFMessagePortCreateLocal/Remote`（具名注册无需 plist）、RunLoop 源或 `CFMessagePortSetDispatchQueue`、reply、invalidation | fork/spawn | 低 |
| M04 | 分布式通知（§5） | `CFNotificationCenterGetDistributedCenter` post/observe（distnoted） | fork/spawn + RunLoop | 低 |
| M05 | pipe / FIFO（§6） | `pipe`/`mkfifo`、O_NONBLOCK、SIGPIPE | fork | 低 |
| M06 | AF_UNIX（§6） | stream + SOCK_DGRAM、SCM_RIGHTS 传 fd、LOCAL_PEERCRED / LOCAL_PEEREID 身份 | fork | 低 |
| M07 | SysV SHM + XSI 信号量（§6） | `shmget/shmat/shmctl` + `semget/semop` | fork | 低 |
| M08 | POSIX shm + mmap（§6） | `shm_open/ftruncate/mmap(MAP_SHARED)` + `sem_open` 互斥（deprecation 告警集中封装） | fork | 低 |
| M09 | kqueue 统一事件面（§6） | `EVFILT_READ`（pipe/uds）、`EVFILT_MACHPORT`、`EVFILT_PROC(NOTE_EXIT)`、`EVFILT_USER` | fork | 低 |
| M10 | 公共库 / harness（§6 横切） | posix_spawn 自身 + `--child <role>` 分派、`_NSGetExecutablePath` 自路径、超时 SIGKILL 清理、mkdtemp/唯一名、错误格式化 | — | — |
| M10b | 负向能力探针（固化文档问题） | `test_probes.c`：`__has_include(<mqueue.h>)==0`、`sem_init` ENOSYS、`SO_PEERCRED` 宏不存在、`LOCAL_PEERCRED/PEEREID` 存在、AF_UNIX 抽象命名空间不可用（bind `sun_path[0]=0` 失败） | 单进程断言 | 低 |

**App Sandbox 横切（§1 表末行/§6）处置**：CI 无沙箱与签名环境，`sandbox-exec` 已弃用 → 不硬造用例；在 `macos/README.md` 映射表标注"未实施，原理见调研档 §6"。

### S2（已完成——原门槛：S1 验收 + 用户放行；交付与验证见 RESULTS.md）

| 编号 | 机制 | 核心 API | CI 风险与守卫 |
|---|---|---|---|
| M11 | MIG（§2.3） | `.defs` + `mig` 生成桩，client/server RPC | 低（Xcode 自带 mig） |
| M12 | fileport fd↔port（§6） | `fileport_makeport/makefd`（SPI，`<sys/fileport.h>`） | 中，skip 守卫 |
| M13 | launchd 生命周期强化（§3） | `KeepAlive`/`ThrottleInterval`、`launchctl kickstart -k` 崩溃重启 | 中（依赖 M02 环境） |
| M14 | Apple Events C API（§5） | `AESendMessage`（CoreServices） | 高（TCC/headless）→ skip 守卫 |
| M15 | Pasteboard C API（§5） | `PasteboardCreate`（Carbon HIToolbox） | 中高 → skip 守卫 |
| M16 | 基准 + 能力探针（对齐 ubuntu S8 模式） | mach_msg/pipe/uds/shm 往返时延与吞吐，`IPC_LAB_ENABLE_BENCH`；bootstrap_register/audit token 声明行为探针 | 低 |

**ObjC-only 机制不实现**（README 限定 C），在 `macos/README.md` 给映射表：NSXPCConnection→XPC C API（M02）；NSMachPort/NSPort→mach_msg（M01）；DO/NSConnection→禁用（§7/§11 已定性）；NSDistributedNotificationCenter→CFNotificationCenter（M04）；NSPasteboard→Pasteboard C API（M15）。

## 6. CMake 与构建规范

- `cmake_minimum_required(VERSION 3.25)`；`project(cross_os_ipc_lab_macos LANGUAGES C)`（仅 C）。
- 编译器闸门：非 **AppleClang** 即 `FATAL_ERROR`（`cmake/compiler_checks.cmake`，对齐 win 的 MSVC-only 模式）。
- 标准：`CMAKE_C_STANDARD 17` + `STANDARD_REQUIRED ON` + `EXTENSIONS OFF`；`add_compile_definitions(_DARWIN_C_SOURCE)`（严格 C17 下暴露 BSD/POSIX API，等价 ubuntu 的 `_GNU_SOURCE` 处理）。
- 告警（ubuntu 同款，不开 `-Werror`）：`-Wall -Wextra -Wpedantic -Wformat=2 -Wshadow`。
- 链接：mach/XPC/SysV shm/kqueue 在 libSystem（无需显式链接）；CoreFoundation 用 `-framework CoreFoundation`；S2 增 CoreServices、Carbon（均为系统框架，符合 README"系统 API"约束）。
- helper `ipc_lab_add_test`（复制 win 形状）：`add_test` + `SKIP_RETURN_CODE 77` + `TIMEOUT` 默认 60s + 可选 `RUN_SERIAL`。
- **构建目录统一 `macos/build/`**（用户指定）：presets `binaryDir=${sourceDir}/build`；CI 两 job 各自独立 VM 均用 `macos/build`，无冲突。
- 选项：`IPC_LAB_SANITIZE`（address,undefined）、`IPC_LAB_ENABLE_BENCH`。
- `check_pure_c` ctest 用例：移植 ubuntu `scripts/check-pure-c.sh`（禁 C++ 源 / 禁 `enable_language(CXX)` / 链接白名单 = 系统框架 + `ipc_*` 目标）。
- 复用模板来源：`git show win:CMakeLists.txt`、`git show win:include/ipc_lab/test.h`、`git show ubuntu:scripts/check-pure-c.sh`、`git show win:CMakePresets.json`。

## 7. 测试框架与跨进程 harness（自建轻量库，对齐 win）

- `test.h/test.c`：`ipc_test_case{name, fn}` 注册表、`IPC_ASSERT/IPC_ASSERT_MSG`、`IPC_SKIP/IPC_SKIP_FMT`（exit 77）、`ipc_test_init/run_cases/finish`；入口 `int main`（win 为 `wmain`，需改）。
- `harness.h/harness.c`：`posix_spawn` 拉起自身 + `--child <role>` argv 分派（win 的 Job Object → 进程组 + 超时 SIGKILL）；`_NSGetExecutablePath` 解析自身绝对路径（launchd plist `ProgramArguments` / spawn 必需）；`mkdtemp` 临时目录、唯一名、超时清理。

## 8. CI 工作流全文（根目录 `.github/workflows/macos-ipc.yml`）

```yaml
name: macos-ipc
on:
  push:
    branches: [macos]
    paths:
      - "macos/**"
      - "!.macos/**/*.md"   # 文档不触发；混合提交（含代码）仍触发
      - ".github/workflows/macos-ipc.yml"
  pull_request:
    branches: [macos]
    paths:                   # 与 push 同一过滤
      - "macos/**"
      - "!.macos/**/*.md"
      - ".github/workflows/macos-ipc.yml"
  workflow_dispatch:

permissions:
  contents: read

concurrency:
  group: macos-ipc-${{ github.ref }}
  cancel-in-progress: true

jobs:
  build-test:
    runs-on: macos-26
    timeout-minutes: 30
    steps:
      - uses: actions/checkout@v4
      - name: Environment
        run: |
          sw_vers; xcodebuild -version; clang --version
          cmake --version || brew install cmake
      - name: Configure
        run: cmake -S macos -B macos/build -DCMAKE_BUILD_TYPE=Release -DIPC_LAB_ENABLE_BENCH=ON
      - name: Build
        run: cmake --build macos/build --parallel
      - name: Test
        run: ctest --test-dir macos/build --output-on-failure --verbose
  sanitizer:
    runs-on: macos-26
    timeout-minutes: 40
    steps:
      - uses: actions/checkout@v4
      - name: Configure (ASan+UBSan)
        run: cmake -S macos -B macos/build -DCMAKE_BUILD_TYPE=Debug -DIPC_LAB_SANITIZE=address,undefined -DIPC_LAB_ENABLE_BENCH=ON
      - name: Build
        run: cmake --build macos/build --parallel
      - name: Test
        run: ctest --test-dir macos/build --output-on-failure --verbose
```

注：两 job 各自使用全新 VM，共用相对路径 `macos/build` 无冲突；sanitizer job 中 launchd 拉起的 helper 未经插桩属预期，不判失败。若仓库为私有，macOS 分钟按 10× 计费——已用 paths 过滤 + concurrency 缓解。

## 9. SDK API 探针（`scripts/probe-sdk-apis.sh`，支撑文档定稿）

- `xcrun --show-sdk-path` 下 grep `API_AVAILABLE`：`xpc/connection.h` 的 `set_peer_code_signing_requirement`（预期 12.0）、`set_peer_lightweight_code_requirement`（预期 14.4）、`set_peer_requirement`/`xpc_peer_requirement_t`（预期 26.0）；`xpc_connection_get_audit_token` 声明位置（public vs private 头）。
- `mach/error.h`：`MACH_SEND_Q_FULL` / `MACH_SEND_WOULD_BLOCK` 存在性（文档问题 #13 定夺依据）。
- 负向/正向：`mqueue.h` 不存在、`LOCAL_PEERCRED`/`struct xucred`（`cr_pid`）、`LOCAL_PEEREID` 存在。
- 记录 `sw_vers`/`xcodebuild -version`；输出 markdown 表进 CI 日志并留档 `macos/RESULTS.md`。
- 可选非阻塞：`curl` support.apple.com/zh-cn/109033 快照官方版本页（供文档 §9 核验）。

## 10. 实施步骤（每步一次 push→CI 验证迭代；判据 = 新增用例绿 + 双 job 绿）

1. **骨架**：建 macos 分支 → 目录骨架 + CMake/presets/闸门 + test 框架/harness（含 `_NSGetExecutablePath`、唯一名）+ `PLAN.md` 入库 + `test_toolchain_spike` + 根目录 CI workflow + 检查 `.gitattributes` 对 `*.sh` 的 LF 约束（缺失则补）→ push 验证 Actions。
2. **BSD 批量**：M05、M06（SCM_RIGHTS/LOCAL_PEERCRED/PEEREID）、M07、M08。
3. **Mach/kqueue 批量**：M01（单进程多线程全语义）、M09、M10b 负向探针。
4. **CF/XPC 批量**：M03、M04、M02（plist 生成/launchctl bootstrap/回退/skip）+ M01 跨进程补充用例（复用 M02 的 launchd harness 传 send right）。
5. **合规与探针**：`check-pure-c.sh`、`probe-sdk-apis.sh`、`test_common`。
6. **收尾 S1**：`apps/ipc_demo.c`、`macos/README.md`（含 ObjC-only 映射表 + Sandbox 处置说明）、`ARCHITECTURE.md`、`RESULTS.md`（探针留档）。
7. **文档修订**（用户批复 §3 清单后即可执行，独立提交）：按批复结论 + 探针结果修改 `docs/macOS-IPC机制调研.md`，提交 macos 分支（`docs(macos): …`，修订处标注依据）。
8. **S2**（待用户放行）：M11→M12→M13→M14/M15（skip 守卫）→ M16。
9. **总收尾**：`RESULTS.md` 汇总 + `code-readme.md`。

## 11. 验证方式

- 每个 S1 步骤 = 一次 push → Actions 双 job（Release + ASan/UBSan）全绿；失败读完整 ctest 输出后修复再推。
- 覆盖矩阵：调研档 §1 机制表每行 ↔ ctest 用例 / ObjC-only 映射标注 / 不可用负向探针 / Sandbox 处置说明，四选一，无遗漏行。
- M02 附 `launchctl print gui/$(id -u)` 服务状态日志；skip 用例（exit 77）在日志标注原因。
- 最终验收：ctest 全绿（含 sanitizer）、`check_pure_c` 通过、`ipc_demo` 串跑全部已实现机制、`RESULTS.md` 含探针表。

## 12. 风险与对策

| 风险 | 对策 |
|---|---|
| headless runner 的 launchd gui 域不确定 | M02 主路径 `launchctl bootstrap gui/$(id -u)`；回退 sudo 系统域；再回退 `IPC_SKIP(77)` + 诊断日志 |
| fork 不继承 Mach port right | 设计已规避：M01 全语义走线程；跨进程传 right 走 launchd/XPC endpoint（官方推荐模式） |
| XPC peer requirement 校验需要签名 | CI 用 `codesign` ad-hoc 签名 + identifier 匹配；失败降级为"API 可调用"验证 |
| `sem_open` deprecated 告警 | 集中封装 + 注释；备选 M07 XSI 信号量 |
| Apple Events / Pasteboard 受 TCC 限制 | skip 守卫 + 日志标注，不计失败 |
| macos-26 镜像漂移（Xcode/CMake 版本） | CI 首步打印版本；CMake 缺失 brew 兜底；必要时 `DEVELOPER_DIR` 锁 Xcode |
| 私有仓库 macOS 分钟 10× 计费 | paths 过滤 + concurrency 取消旧跑；S2 受限项默认 skip 短路 |
| 文档"27 Golden Gate"等版本论断无法本地核验 | 不阻塞；探针记录 `sw_vers`，修订时按用户批复处理 |

## 13. 执行门槛

1. 新会话执行本计划前：先通读本文件并用 `git branch -av` 复核分支时点（时点快照见 §1）。
2. **开始编码需用户【正式开发】指令**（若新会话启动提示词已声明"正式开发"，则视为已授权）。
3. §3 文档问题清单待用户**逐条批复**后才修改 `docs/macOS-IPC机制调研.md`（提交在 macos 分支）。
4. 本地无 macOS：每轮编码 → push macos 分支 → 读 Actions 日志 → 修复/下一批；push 前静态自查（纯 C、无 C++ 构造、头 guard、告警项、唯一名）。
5. S2 启动需 S1 验收 + 用户另行放行。

## 附录 A：新会话启动提示词（复制即用）

```text
请阅读本仓库 macos/PLAN.md（macOS 分支实施规划，自包含蓝图），按其执行 macOS 分支开发：
1. 复核分支时点后，基于 main 创建/更新 macos 分支，将 macos/PLAN.md 与根目录 .github/workflows/macos-ipc.yml 纳入首个骨架提交；
2. 按 PLAN.md §10 步骤分批实现 S1 机制（纯 C17 + clang + CMake，构建目录 macos/build），每批 push 后依据 GitHub Actions（macos-26 runner）日志迭代修复；
3. CI 触发与强度遵循 PLAN.md §8；测试一律经 ctest，skip 用例 exit 77；
4. docs/macOS-IPC机制调研.md 的问题清单（PLAN.md §3）未经我逐条批复不得修改；S2 未经我放行不得开始。
请先复述你对计划的理解与第一批（步骤 1 骨架）将要落地的内容，待我发出【正式开发】指令后再开始编码。
（如需跳过确认直接开工：删除上一句"请先复述……【正式开发】指令后再开始编码"即可。）
```

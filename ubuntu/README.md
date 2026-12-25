# Ubuntu (Linux) 系统 IPC 实验工程

纯 C17、gcc、CMake 构建的 Linux IPC 机制实验与自动验证工程，覆盖 `docs/Linux-IPC机制调研.md` 中 M01–M16 全部机制。禁止 C++ 源文件/库/运行时，禁止任何第三方库；`io_uring` 使用 `<linux/io_uring.h>` 裸 syscall，D-Bus 为纯 C 最小线格式与 SASL EXTERNAL 握手自测。

## 目录与构建

- 顶层 CMake：`ubuntu/CMakeLists.txt`（`LANGUAGES C`、gcc 闸门、`CMAKE_C_STANDARD 17`、`CMAKE_C_EXTENSIONS OFF`、`_GNU_SOURCE`、`-pthread`）
- 构建目录：`ubuntu/build/`（Debug）、`ubuntu/build-release/`（Release）
- 公共库：`ipc_lab_common`（自建纯 C 测试框架、fork/execv 双进程夹具、单调时钟看门狗、能力探针）
- 机制库：`src/ipc/` 下 M01–M16 各自独立静态库 `libipc_lab_mXX.a`
- 测试：`tests/test_*.c` 各自独立可执行文件并注册 CTest；`SKIP_RETURN_CODE 77`
- 演示：`apps/ipc_demo.c` → `ipc_demo`

```bash
cmake -S ubuntu -B ubuntu/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ubuntu/build -j
ctest --test-dir ubuntu/build --output-on-failure

cmake -S ubuntu -B ubuntu/build-release -DCMAKE_BUILD_TYPE=Release
cmake --build ubuntu/build-release -j
ctest --test-dir ubuntu/build-release --output-on-failure

bash ubuntu/scripts/run-all.sh            # 配置/构建/CTest/残留扫描
bash ubuntu/scripts/run-all.sh --release  # 含 Release 验证
bash ubuntu/scripts/run-all.sh --bench    # S8-3 基准（opt-in）
bash ubuntu/scripts/run-all.sh --sanitize # S8-5 ASan+UBSan 轮
bash ubuntu/scripts/check-pure-c.sh       # 纯 C17 合规扫描（已注册为 CTest）
```

### S8 构建选项（见 PLAN.md §15）

| 选项 | 默认 | 说明 |
|---|---|---|
| `IPC_LAB_ENABLE_BENCH` | OFF | 注册 `test_bench`（pipe/AF_UNIX/SysV/POSIX MQ/futex RTT、io_uring NOP 吞吐），标签 `benchmark` |
| `IPC_LAB_SANITIZE` | 空 | 注入 `-fsanitize=<值> -fno-omit-frame-pointer -g`，取值 `address`/`undefined`/`address,undefined`，用于独立 `build-sanitize/` 验证轮 |

## 运行演示

```bash
ubuntu/build/ipc_demo --mechanism m01 --role parent
ubuntu/build/ipc_demo --mechanism m13 --role parent
ubuntu/build/ipc_demo --mechanism m16 --role parent
```

`--mechanism` 接受 `m01`–`m16`，`--role` 接受 `parent` / `child`（M01/M02 由 parent 经 `fork`+`execv` 自启动 `child` 角色）。

## CTest 标签

`ipc`（全部）、`unit`、`cross-process`、`signal`、`socket`、`event-loop`、`probe`、`legacy`、`modern`、`boundary`（S8-1）、`combo`（S8-2）、`benchmark`（S8-3，需 `IPC_LAB_ENABLE_BENCH=ON`）。

```bash
ctest --test-dir ubuntu/build -L probe --output-on-failure
ctest --test-dir ubuntu/build -LE probe --output-on-failure
ctest --test-dir ubuntu/build -L boundary --output-on-failure
ctest --test-dir ubuntu/build -L combo --output-on-failure
```

## 测试框架与夹具约定

- 自建断言：`IPC_ASSERT`、`IPC_ASSERT_MSG`、`IPC_ASSERT_ERRNO`、`IPC_SKIP`、`IPC_TEST_RUN`；输出 `[PASS]/[FAIL]/[SKIP]` 与文件行号、errno。
- 退出码：全通过 0；任一失败 1；纯跳过 77（CTest SKIP）；混合 pass+skip 返回 0 并汇总 skip 原因。
- 双进程夹具：`fork()` 后子进程仅调用异步信号安全函数直至 `execv("/proc/self/exe", "--child <role> ...")`；`PR_SET_PDEATHSIG(SIGKILL)` 后核对 `getppid()` 消除竞态；父子双端 `setpgid`；`clock_gettime(CLOCK_MONOTONIC)` 有界等待 + `waitpid(WNOHANG)` + 超时 `kill(-pid, SIGKILL)`；禁用 `alarm()`/`SIGALRM`。
- fd 继承：默认 `O_CLOEXEC`/`SOCK_CLOEXEC`，仅对显式 `inherit_fd` 清除 `FD_CLOEXEC`。
- 命名与清理：对象名 `ipc_lab_<module>_<pid>_<seq>`（<96 字节），临时目录 `/tmp/ipc-lab-XXXXXX`；单出口 `cleanup` 显式 `mq_unlink`/`shm_unlink`/`sem_unlink`/`IPC_RMID`/`unlink`/`rmdir`；设置 `IPC_LAB_KEEP_TEMP=1` 可保留临时文件排障。

## 注意事项与边界

- 不修改任何系统配置（sysctl/seccomp/挂载/内核模块/装包）；不触碰 `win/`、`macos/` 与其他文档。
- 资源上限遵循本机实测：`msg_max=10`、`msgsize_max=8192`、`queues_max=256`、SysV `msgmax=8192`、`msgmnb=16384`。
- 环境不允许的机制以 CTest 退出码 77 SKIP，并记录实际 errno；详见 `ubuntu/RESULTS.md`。
- 补充测试（S8）：边界与错误注入（`tests/test_edge_cases*.c`）、机制组合（`tests/test_combo.c`）、基准（`tests/test_bench.c`，opt-in）、扩展探针（`test_probes_process_vm/fanotify/hugetlb/vmsplice_tee`），设计见 `ubuntu/PLAN.md` §15，实测见 `ubuntu/RESULTS.md` §七–§九。
- 实现规划与决策基线见 `ubuntu/PLAN.md`。

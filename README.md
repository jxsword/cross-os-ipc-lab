主流操作系统 macos/linux/windows IPC 实现的所有方式研究。

3 类系统分别创建 3 个 git 分支：win、ubuntu、macos，分别在对应的子目录 win、ubuntu、macos 下进行开发。

使用 cmake 构建，编程语言使用 C 语言，标准使用 C17。源码禁止使用 C++ 语言，禁止引入 C++ 库依赖和运行时依赖，单元测试等测试框架使用纯 C 语言库（可含具体 OS 的系统 API），可自建轻量级库或引入第三方库。

所有 IPC 的实现必须使用标准 C 语言库和系统 API，禁止引用第三方库。

编译器选择：macos 默认 clang，ubuntu 默认 gcc，windows 默认 msvc。

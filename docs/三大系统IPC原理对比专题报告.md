---
文档性质：正式调研报告分档（按《三大系统IPC机制调研计划.md》第 14 章拆分）
时间基准：2026-12-22（Asia/Shanghai）
数据截至：2026-12-22
对应骨架章节：5.x / 6.x / 7.x / 8.4 / 8.5 汇总 / 11.x / 12.x / 13.2-13.4 / 14.x
口径摘要版本：v1.0（正式调研核验后修订）
术语表指针：`IPC术语中英文对照表.md`（138 条，唯一术语锚点）
规范定义位置：`三大系统IPC原理对比专题报告.md`（L0~L3、12+6 维、打分口径、范式决策、图形语法、证据分级、官方 URL 全表）
---

# 三大系统 IPC 原理与实现差异专题对比报告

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

## 完整口径定义（方案 B：唯一权威定义位置）

### L0~L3 四层模型与范式分派
L0 场景层（纯结构化，不出现内核术语）→ L1 接口层（结构化为主 + 可选 OOP 契约段）→ L2 系统抽象层（结构化+OOP 混合）→ L3 内核实现层（纯结构化）。核心机制走完 L3，遗留/边缘只到 L2；第 7 章严格按同一套编号在同层对照。描述范式决策：**两者都要、按层分派、结构化为主线**；OOP 术语仅用于官方明示对象模型/IDL 的框架层，内核对象不拟人化、不构造继承体系。决策树：机制存在官方明示对象模型/IDL → L1 追加对象契约段、L2 用 OOP 术语 + PlantUML Class/Object 图；否则全程结构化；无论是否，L0 与 L3 一律结构化。

### 12 主维 + 6 扩展维
12 主维：数据形态与消息边界、吞吐/延迟（定性）、拷贝与零拷贝、同步与通知、命名与发现、生命周期与资源回收、安全与身份校验、跨主机能力、实现复杂度、维护/调试成本、可移植性、版本/发行版可用性。6 扩展维：①官方推荐度/弃用状态/支持起点、②身份校验强度与攻击面、③故障模式与生命周期托管（三项强制进入选择策略矩阵）、④类型系统与 IDL、⑤可观测性工具链、⑥实时性/尾延迟与容器沙箱可用性/标准化与厂商锁定。

### 打分口径与主观性声明
1–5 分；每维写明 1 分端与 5 分端含义；分组权重与打分依据一并给出；分数为基于官方原理与定性比较的工程判断，非实测基准；第三方实测性能数据不进结论，仅列待验证项。

### 图形语法决策总原则
Mermaid 为默认基线；当且仅当该逻辑存在 Mermaid 无法完整承载的语义时，用候选语法画互补图承载缺口语义，不替换、不同义重复；每机制族至少保留 1 张 Mermaid 主图。四条判据：语义完备性、标注承载力（5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期）、规模与布局可控、可独立渲染。7 行缺口→语法映射见 §制图规范；兜底条件须登记「离候选决策 + 缺口说明」且不替代 Mermaid 主图。

### 证据分级与标注格式
S 官方规范/文档；A 官方实现与发布物；B 厂商官方社区；C 学术/经典著作（仅作旁证）；禁止未验证第三方博客、聚合站、问答站结论、AI 生成内容作为结论依据。锚点格式 `<级别>-<档前缀>-<序号>`；版本/发行版矩阵逐格给锚点；无锚点标「待验证/未确认」；「官方明示」/「合理推断（需验证）」二分，后者不得进结论与矩阵；OOP 术语须官方明示。

---

## §0 大纲偏差与修正登记


> 时间基准 2026-12-22。本表是「过程若发现实际和大纲不符的指出并修正」的正式登记，单点维护于《三大系统IPC原理对比专题报告.md》§0；三份系统档各保留本档相关条目摘要。
> 口径：仅登记经 S/A/B 级官方来源复核、会改变结论/版本/选型/验收的偏差；底稿误判经复算驳回的亦登记，避免把错误核验结果带进报告。

### A. 大纲断言与官方实际不符（已就地修正）

| # | 大纲位置 | 原断言 | 核验结果（含官方依据） | 修正后写入 | 影响范围 |
|---|---|---|---|---|---|
| 1 | 0.2 版本快照 | Apple 官方支持页在 2026-12-22 列出的最新版本为 macOS 27 Golden Gate **27.2.1** | 官方支持页明示最新为 **27.3.1**；同页 Tahoe 26.7.5、Sequoia 15.8.5、Sonoma 14.8.10、Ventura 13.7.8（S，https://support.apple.com/zh-cn/109033）；27.2.1 为前一补丁版本 | 全报告版本快照改为 27.3.1，并注明该页滚动更新、须记录核验日期 | 0.2、8.2、4 章、版本 timeline 图 G-C-06、术语表 |
| 2 | 0.2 / 0.5 / 8.1 | Windows 11 版本信息页列 26H2 于 2026-09-29 发布；26H1 为面向新设备的版本，非就地更新 | **属实**（S，https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information：26H2 2026-09-29、26H1 2026-02-10、26300.10253/28000.3784）。但版本轴须补正：就地更新轴 24H2→25H2→26H2 与**新设备轴 26H1 并行且不合流**，另有 LTSC 轴与月度累积更新轴 | 保留断言，补写三条轴的区分及 26H1 不合流说明；图 G-C-04 按此绘制 | 0.2、0.5、8.1、Windows 档版本矩阵 |
| 3 | 9 清单第 1 条 | Remote Mailslots：Windows Server 2025「**不再支持**」 | 官方措辞为「远程 Mailslot **已弃用**」：最初在 MS-DOS 引入，过时、不可靠、不安全；在 Win11 Insider 25314 默认禁用（S，https://learn.microsoft.com/zh-cn/windows-server/get-started-19/removed-features-19?tabs=ws25）；Tech Community 原文为「will get officially deprecated in the next release ... can eventually be removed altogether」（B，https://techcommunity.microsoft.com/blog/filecab/the-beginning-of-the-end-of-remote-mailslots-as-part-of-windows-insider/3762048） | 改为「已弃用 + 25314 起默认禁用 + 未来版本可能移除且移除前有公开警告」，删去「不再支持/已移除」 | 9、Windows 档乙型事件、术语表 Mailslot/Remote Mailslot Protocol、图 G-C-09 |
| 4 | 9 清单第 5 条 / 8.2 | 「**Ventura 13 起**鼓励改用代码签名要求 / audit token（官方 API 提供 `xpc_connection_set_peer_*_requirement` 系列）」 | 分级时间线：C 侧 `xpc_connection_set_peer_code_signing_requirement` **macOS 12.0+**（S，https://developer.apple.com/documentation/xpc/xpc_connection_set_peer_code_signing_requirement(_:_:)）；`NSXPCConnection setCodeSigningRequirement` **13.0+**（S，https://developer.apple.com/cn/documentation/foundation/nsxpcconnection/setcodesigningrequirement(_:)）；lightweight code requirement **14.4**；`xpc_connection_set_peer_requirement` / `xpc_peer_requirement_t` / `xpc_listener_set_peer_requirement` **26.0+**（S，https://developer.apple.com/br/documentation/xpc/xpc_connection_set_peer_requirement；B，Apple Dev Forums 681053） | 删去「Ventura 13 起」整体化表述，改为 12.0→13.0→14.4→26.0 四级时间线，并注明 audit token 与代码签名要求是两代不同抽象 | 9、4 章、8.2、macOS 档乙型事件、术语表 Code Signing Requirement/Audit Token |
| 5 | 0.5 / 8.3 | pidfd「5.3 起及 **6.5**/6.9 增强」；io_uring 5.1 起 | 官方 man-pages：5.1 `pidfd_send_signal`、5.3 `pidfd_open`、5.6 `pidfd_getfd`、5.10 `PIDFD_NONBLOCK`、6.9 `PIDFD_THREAD`/pidfs；**未找到 6.5 的 S/A 依据**（S，https://www.kernel.org/doc/man-pages/online/pages/man2/pidfd_open.2.html 、 https://www.kernel.org/doc/man-pages/online/pages/man2/pidfd_getfd.2.html）。io_uring 5.1 起属实 | 删去 6.5，改为「5.1/5.3/5.6/5.10/6.9」精确锚点；6.5 列入待验证项池 | 0.5、8.3、Linux 档版本轴与术语表 PID File Descriptor、图 G-C-05 |
| 6 | 9 第 6 条 / 0.3 | 「Linux 无『移除』级事件」 | 未发现经典 IPC API 整体移除；但存在 IPC namespace 隔离、io_uring 受 seccomp/容器默认策略禁用与 `io_uring_disabled` sysctl 等**受限**事实（S/A，ipc_namespaces(7)、Docker/内核发布物） | 改为「未发现经典 API 整体移除；存在隔离、默认禁用与系统级关闭」，乙型按受限而非移除深入分析 | 0.3、9、Linux 档乙型事件 |
| 7 | 12.2.1 | `https://techcommunity.microsoft.com/t5/excel/excel/m-p/3762048` 作为 Remote Mailslots 证据 | 该路径指向 Excel 板块、与目标文章无关；真实文章为 filecab 博客 `/blog/filecab/the-beginning-of-the-end-of-remote-mailslots-as-part-of-windows-insider/3762048`（B） | 替换 URL，Excel 板块链接删除 | 12.2.1、对比报告 URL 全表、Windows 档引用 |
| 8 | 12.2.1 | `https://learn.microsoft.com/zh-hk/windows-server/get-started/removed-deprecated-features-windows-server-2019` 作为 Server 2025「不再支持」依据 | 路径可访问但已泛化、不绑定 Server 2019；现行内容落在 `removed-features-19?tabs=ws25` 且措辞为「已弃用」 | 主引用改为现行页，旧链接标「已迁移/内容泛化」 | 12.2.1、9、URL 全表 |
| 9 | 12.2.1 | `https://msdn.microsoft.com/zh-cn/library/aa365574.aspx` 作为规范入口 | 旧 MSDN 永久链接仍重定向可用，但非规范入口 | 规范入口改为 `https://learn.microsoft.com/zh-cn/windows/win32/ipc/interprocess-communications`，旧链接标「重定向可用，非规范」 | 12.2.1、URL 全表 |
| 10 | 12.2.2 | `https://support.apple.com/zh-cn/HT201260` | 旧 ID 仍有效并跳转至现行 ID 109033，标题「确定你的 Mac 使用的是哪个 macOS 版本」 | 保留旧 ID 并注明跳转，主引用用 109033 | 12.2.2、URL 全表、macOS 档版本轴 |
| 11 | 12.2.2 | `https://developer-rno.apple.com/library/archive/.../Mach/Mach.html` | `developer-rno.apple.com` 为区域镜像域名；官方规范域名为 `developer.apple.com`，归档路径可访问且内容完整 | 全部改为 `https://developer.apple.com/library/archive/documentation/Darwin/Conceptual/KernelProgramming/Mach/Mach.html` | 12.2.2、URL 全表、macOS 档 Mach 章节 |
| 12 | 12.2.2 | Creating XPC Services 旧归档页 | 内容已并入 XPC 概览等现代文档，旧 archive 路径可能 404 | 以 `https://developer.apple.com/documentation/xpc` 为权威入口，旧路径标「可能失效」 | 12.2.2、URL 全表 |
| 13 | 12.2.3 | `https://www.kernel.org/doc/Documentation/` 作为内核文档入口 | 旧路径历史上可用，现代文档已迁至 `docs` 体系；`latest` 会漂移，不宜作可复现引用 | 同时给 `https://www.kernel.org/doc/html/latest/` 与具体 `.html` 页面，并记访问日期与 man-pages tarball 版本（本次所见 6.19，2026-02-08） | 12.2.3、URL 全表、Linux 档引用 |
| 14 | 11.2 语法分布预估 | Mermaid 约 55~58、PlantUML 约 9~11、Graphviz 约 8~10、机动 2 | 按 11.3 缺口映射逐行登记后的实际分布为 **Mermaid 53 / PlantUML 2 / Graphviz 20**（含机动 2）；11 项队列内部结构图、命名空间树与谱系图按第 1/5 行必须用 DOT，故 Graphviz 显著高于预估 | 11.2 预估行改为「以逐行登记为准；实际 53/2/20」，并在图预算登记表中说明；不改动 75 张总量与 11.3 映射规则 | 11.2、11.4、13.2、对比报告制图规范 |

### B. 大纲口径需补充/澄清（非错误，正式调研已落实）

| # | 位置 | 说明 | 落实方式 |
|---|---|---|---|
| 15 | 13.2 / 14.5 | 「按文件 18/26/18/13」与「按层 34/11/14/16」是同一 75 的**两种切分口径**（文件边界 vs 层/类别），不是两套互斥分母 | 图预算登记表同时给出两种汇总并注明口径；验收按两种口径各校验一次 |
| 16 | 3.x / 7.2 | XNU 与 NT 均为**混合内核**；Mach+BSD+IOKit 同址，NT Executive 在内核；「微内核 IPC 是唯一原语」为绝对化表述 | 全文统一「混合内核」，同层对照注明「对照在结构化维度上进行，OOP 契约为框架层局部补充」 |
| 17 | 1.6 / 7.1 | 「零拷贝」缺统一口径 | 全文按「用户↔内核」拷贝次数计；共享映射仍有缺页/页表成本；io_uring zc send 仍可能回退拷贝，列入待验证 |
| 18 | 10.1 | 发行版大版本号不等于内核特性；RHEL 回移、Ubuntu HWE、WSL1/WSL2 分层、容器共享宿主内核 | 发行版矩阵拆「内核版本+config / libc+init / D-Bus 实现 / ns+seccomp+LSM 策略 / 容器裁剪」逐格标注，三层归因 |
| 19 | 13.3.1 | 术语表部分条目译名/简介需对齐官方（AppContainer、ALPC、LRPC、Mailslot、Mach Port Right、Code Signing Requirement、io_uring、memfd、pidfd、SCM_RIGHTS、SysV IPC、MQ、LSM、seccomp、Binder、D-Bus、MACF、OOL、Thread Migration、Zero-Copy 等） | 术语表就地修正简介/中文，保持 138 条、4 列、英文全称升序不变；修正清单见术语表末「核验修正说明」 |
| 20 | 12.3 | 正式调研核验后新增/替换的官方来源需回填 URL 全表 | 对比报告 URL 全表设「正式调研新增/替换条目」小节，仍单点维护，各档用锚点编号引用 |

### C. 中间核验结论经复算驳回（防止错误修正进入报告）

| # | 底稿结论 | 复算结果 | 处理 |
|---|---|---|---|
| 21 | 对比底稿称「13.3.1 声称 138 条无法复算，建议改为 ≥120 条」 | 对大纲 559–698 行逐行复算：**恰好 138 条**，4 列齐全，英文全称不区分大小写严格升序（首 Access Control List，末 Zero-Copy），0 处排序不一致 | 驳回；术语表保持 138 条口径，仅在表末登记简介/译名修正 |
| 22 | 对比底稿把第 9 章「乙型 6 条舍弃事件清单」解读为「连接建立/消息发送/…/资源回收」6 个生命周期步骤，并据此要求改写 9 章措辞 | 大纲第 9 章明确为 **6 条舍弃/弃用/受限事件**（D-W-01~03、D-M-01~02、D-L-01），有固定模板与全局编号 | 驳回；9 章保留 6 条事件清单，对比报告只置「跨系统舍弃模式对照」小结，图 G-C-09 按事件时间线绘制 |
| 23 | 对比底稿把 11 项必做队列图清单改写为另一套（含 pipe/FIFO 环形缓冲、Unix domain stream 等） | 大纲 11.2 原清单为 SysV mq、POSIX mq、Mach port、ALPC、D-Bus、io_uring SQ/CQ、Mailslot、XPC 消息队列、eventfd/signalfd、CFMessagePort、Binder，共 11 项 | 驳回；图预算严格按原 11 项分配（Windows 2 / Linux 6 / macOS 3），逐行登记见 `raw/2026-12-22_图库与逐行登记_自检_01.md` |
| 24 | 对比底稿把 18/26/18/13 解释为「导论与总览/机制详解/对比与策略/附录与术语」 | 大纲 14.5 明确为**文件 1 Windows / 文件 2 Linux / 文件 3 macOS / 文件 4 对比报告** | 驳回；按文件分配维持 18/26/18/13 |

### D. 就地修正清单（哪些报告章节已改）

- `Windows-IPC机制调研.md`：版本矩阵 26H1 并行轴说明；乙型 D-W-01 措辞由「不再支持」改「已弃用 + 25314 默认禁用」；引用 URL 换成现行页；术语按表对齐。
- `Linux-IPC机制调研.md`：内核版本轴删除 6.5、补 5.1/5.6/5.10/6.9；乙型第 6 条改为「经典 API 未整体移除，但存在隔离/默认禁用/系统级关闭」；发行版矩阵按三层归因逐格标注。
- `macOS-IPC机制调研.md`：版本轴终点 27.3.1 及各补丁号；乙型 D-M-02 改四级时间线；Mach Overview 与版本页 URL 改规范域名/现行 ID。
- `三大系统IPC原理对比专题报告.md`：版本快照、URL 全表、语法分布预估、图预算双口径说明、§0 偏差登记总表。
- `IPC术语中英文对照表.md`：27 条简介/译名就地修正，条数与排序不变。

---

> 时间基准：2026-12-22（Asia/Shanghai）。适用范围：Linux（宏内核）、XNU（macOS 混合内核）、NT（Windows 混合内核）。本报告为**正式调研正文**，供后续加工使用；不含程序代码，图表仅使用 mermaid/plantuml/dot。
> 证据分级：S=官方规范/文档；A=官方实现与发布物；B=官方社区/WWDC；C=学术旁证。禁止未验证第三方结论进入最终结论；本文所有"性能排序"均为基于原理的定性工程判断，非实测基准。

## 摘要（核心结论）

1. **三大系统 IPC 的数据面只有两类**：内核拷贝（管道、socket、消息队列、Mach message、ALPC message）与共享映射（shm/memfd、Mach VM、NT Section）。所有"零拷贝"宣称本质是减少用户态往返或把拷贝推迟到缺页，而非消灭拷贝；io_uring 的 `sendmsg_zc` 仅对网络发送路径给出"未回退到拷贝"的 CQE 反馈，本身仍可能回退拷贝[6]。
2. **命名与生命周期模型是真正的分水岭**：Linux 用 fd + 文件系统路径/抽象命名空间；XNU 用 Mach port right（能力）+ launchd 按需启动；NT 用 handle + 对象管理器目录 + SCM/服务宿主。选择 IPC 时，"谁启动谁、谁回收谁、如何验证对端"比吞吐更常成为决定因素。
3. **官方推荐方向一致收敛**：Linux 偏向 fd 化（memfd、pidfd、io_uring、SCM_RIGHTS）；Apple 明确要求**不要直接使用 Mach IPC trap**，改用 XPC/MIG[3]；Microsoft 对新的桌面 IPC 推荐"命名管道本地请求/响应 + 复用现有 COM/RPC 契约"，不推荐注册表作为新 IPC 协议[4]。
4. **版本快照需修正**：macOS 27 Golden Gate 在 2026-12-22 的最新版本为 **27.3.1**（Apple 支持页明示），大纲写的 27.2.1 是次新版本；Windows 11 26H2 于 2026-09-29 正式发布属实[1][2]。
5. **75 张图预算算术成立**（34+11+14+4+10+2=75），但按文件分配 18/26/18/13=75 只在"文件边界"口径下成立；若按"层级"口径（L1/L2/L3/其他）则为 34/11/14/16=75，两种口径必须在大纲中二选一并写明，否则验收清单会出现两套互斥分母。

---

## 1. 12 主维跨系统对齐大表

> 说明：XNU 列为 macOS 视角；NT 列为 Windows 视角。"—"表示该系统无对应原生机制（可用兼容层模拟）。

| # | 主维 | Linux | XNU (macOS) | NT (Windows) |
|---|---|---|---|---|
| 1 | 数据形态与消息边界 | 字节流（pipe/FIFO/TCP）；保留边界（Unix dgram/seqpacket、System V/POSIX MQ）；共享区无边界 | Mach message 为**结构化消息**（含 descriptor、port right、OOL 内存）；XPC 为字典化结构化消息；BSD 层 socket/pipe 为字节流 | 命名/匿名管道为字节流；mailslot 为定长消息（域广播 ≤400 B）[5]；ALPC/RPC 为结构化消息；Section 为共享区 |
| 2 | 吞吐/延迟（定性） | 共享内存最高；pipe/Unix socket 次之；System V MQ 因每次系统调用+复制偏低 | Mach 消息跨 task 复制成本高，但 OOL 描述符可传大块不内联复制；XPC 有 launchd 启动与字典序列化开销 | 命名管道在 Windows 上常是内核态最快传输；ALPC 为同机 RPC 优化路径；Section 共享最快但需自管同步 |
| 3 | 拷贝与零拷贝 | pipe/socket 至少 2 次拷贝；`splice`/`vmsplice`/`sendfile` 可降为 1 次或页引用；mmap 共享为 0 次数据拷贝（有缺页）；SCM_RIGHTS 传 fd 不复制数据 | Mach OOL 内存以**页映射**方式传递，接收方获得映射而非完整拷贝；XPC 对大数据用 `xpc_shmem`/描述符 | 命名管道为拷贝；`FILE_MAP_*` + Section 为共享映射；ALPC 支持 section 传大块；`TransmitFile` 为内核态零拷贝发送 |
| 4 | 同步与通知 | read/write 阻塞、poll/select/epoll、futex、eventfd、signalfd、io_uring 完成队列 | `mach_msg` 收发即阻塞/超时；dispatch source/RunLoop 通知；`pthread`+`dispatch_semaphore` | Wait 系列（事件/信号量/互斥）+ IOCP 完成端口；ALPC 有完成与回调语义 |
| 5 | 命名与发现 | 文件系统路径、abstract socket（Linux 私有）、System V key/ftok、POSIX mq 名；无全局服务目录（由 D-Bus/systemd 补） | Mach service name 由 launchd 引导（bootstrap），XPC service 名嵌入 bundle；port right 本身不命名 | 对象管理器目录（`\BaseNamedObjects` 等）、ALPC port 名、COM 类（CLSID）+ 激活、RPC endpoint mapper |
| 6 | 生命周期与资源回收 | fd 引用计数 + 最后 close 回收；System V IPC 内核持久（需 ipcrm 或 IPC_NAMESPACE 退出）；PID namespace 与 cgroup 可自动清 | port right 引用计数；XPC service 随客户端进程生命周期（XPC service 型）或由 launchd 按需启停；LaunchDaemon 常驻 | handle 引用计数 + 对象管理器回收；服务由 SCM/服务宿主托管；COM 对象引用计数（AddRef/Release） |
| 7 | 安全与身份校验 | UID/GID + 权限位 + capabilities + LSM(SELinux/Smack/BPF) + namespace；SCM_CREDENTIALS/SCM_RIGHTS | port right 即**能力**；audit token + code signing requirement + entitlement + MACF/SIP/沙箱；XPC 可校验对端 entitlement[3] | DACL/SACL + 完整性级别（IL）+ 特权 + AppContainer；COM 有启动/访问 ACL；ALPC 可查询客户端 token |
| 8 | 跨主机能力 | 无（需 TCP/RPC 上层） | 无（需更高层） | mailslot 支持域广播/跨机；命名管道支持 `\\host\pipe`；RPC 原生跨机 |
| 9 | 实现复杂度 | 低（pipe）→ 高（io_uring、共享内存自管同步） | 低（XPC API）→ 很高（直接 Mach trap + MIG） | 中（命名管道）→ 高（ALPC/COM 活化） |
| 10 | 维护/调试成本 | 低：`ss -x`、`lsof`、`ipcs`、`bpftrace`、`/proc` | 中高：`launchctl`、`xpcproxy` 日志、spindump；Mach port 泄漏难定位 | 中：Process Explorer、ETW、WinDbg；COM 活化链复杂 |
| 11 | 可移植性 | POSIX（pipe/FIFO/socket/MQ/shm）好；abstract socket、io_uring 为 Linux 专有 | Mach/XPC 为 Apple 私有；BSD socket 部分可移植 | 命名管道有 POSIX 类似物但语义不同；ALPC/COM 为 Windows 专有；AF_UNIX 自 BS 17063 起可用 |
| 12 | 版本/发行版可用性 | pipe/FIFO/System V IPC 为基线；POSIX MQ 需 `-lrt`；io_uring 需 5.1+，zc send 需 6.0+ | XPC 自 macOS 10.10（NSXPCConnection 10.8/10.9 起）；Mach 为内核基线 | 命名管道/COM 为基线；ALPC 自 Vista 起为内核内部；AF_UNIX 自 Insider 17063 |

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 1：机制族在三大系统的原生支持情况。数据来源：man7(7)、Microsoft Learn、Apple Developer 官方文档 [3][4][5]*

---

## 2. 六个扩展维专项对照（前 3 项为选择策略矩阵强制项）

| 扩展维 | Linux | XNU | NT | 备注 |
|---|---|---|---|---|
| E1 官方推荐度/弃用状态（强制） | pipe/Unix socket/共享内存为推荐基线；System V IPC 可用但受 IPC namespace 约束；io_uring 为推荐异步方向 | **Apple 明示：不要用 Mach IPC trap，改用 XPC 或 MIG**[3]；`thread_set_state`、不安全 exception behavior 在强化运行时下直接崩溃 | 新代码推荐命名管道（本地 req/resp）或复用 COM/RPC 契约；**注册表不推荐作为新 IPC**[4]；DDE/NetDDE、Mailslot 属遗留 | 三系统均存在"低层原语可用但不推荐直用"的一致立场 |
| E2 身份校验强度与攻击面（强制） | 权限位/capability 在端点建立时检查；SCM_CREDENTIALS 可被同 uid 伪造（需 SO_PEERCRED 由内核返回）；抽象 socket 无文件系统权限位，攻击面大 | 最强：对端 code requirement / entitlement 校验由内核与 launchd 支撑；但 Mach port 泄漏=能力泄漏 | 强：token + IL + DACL；命名管道可显式 ACL；AppContainer 限制 loopback 与端点访问 | 能力型（Mach port right、fd 传递）天然比"名字+权限位"更难误用，但更难审计 |
| E3 故障模式与生命周期托管（强制） | 对端崩溃→SIGPIPE/EPIPE；System V 对象内核持久易泄漏；systemd socket activation 可托管 | XPC 连接无效有 invalidation reason；XPC service 崩溃由 launchd 重启；服务型与客户端型生命周期差异大 | 管道断开→ERROR_BROKEN_PIPE；服务崩溃由 SCM 按恢复策略重启；COM 引用计数易出现另一种"泄漏"（僵尸引用） | 三系统都出现"用户态服务管理器托管生命周期"的收敛 |
| E4 类型系统与 IDL | 无内核级 IDL；用户态用 protobuf/Cap'n Proto/D-Bus Introspection | MIG（Mach Interface Generator）为内核级 IDL；XPC 为 `xpc_object_t` 类型化字典 | MIDL（RPC/COM）为成熟 IDL；ALPC 无公开 IDL | 结构化消息是收敛方向；IDL 是"可演进性"的关键 |
| E5 可观测性工具链 | `ipcs`、`ss -x`、`lsof`、`/proc/net/unix`、bpftrace、perf、tracepoint | `launchctl list`、`xpcproxy`、Console、spindump、DTrace/Instruments | ETW、Process Explorer、WinDbg、`whoami /all` | 能力型 IPC 的"谁持有端口"在三者上都弱于"谁持有 fd/句柄" |
| E6 实时性/尾延迟与容器沙箱、标准化、厂商锁定 | PREEMPT_RT 下 pipe/futex 可预测；io_uring 降低系统调用次数；namespace 隔离 IPC；POSIX 标准化好，锁定低 | Mach 消息尾延迟受调度与 payload 复制影响；沙箱（App Sandbox）限制 Mach service 名；Apple 私有 API 锁定高 | ALPC 尾延迟低；AppContainer/Job 对象隔离；命名管道在容器（Windows Container）中受会话隔离；COM/RPC 生态锁定高 | 收敛：异步环（io_uring/IOCP）、特权隔离助手进程、结构化消息 |

---

## 3. 原理比较分析

### 3.1 共同点

**进程隔离是全部机制的前提。** 三系统都把"地址空间不可互访"作为起点，IPC 因此要么是内核中介的拷贝，要么是内核建立的共享映射。数据面只有这两类，没有第三类"神奇零拷贝"。

**内核是可信中介。** 权限检查发生在**端点建立**或**消息入队**时刻，而不是每次读写：Linux 在 `open`/`socketpair`/`msgget` 时按 mode 与 uid/gid 判定；XNU 在 port right 被插入目标命名空间时完成能力转移；NT 在 `CreatePipe`/`CreateNamedPipe` 的 `LPSECURITY_ATTRIBUTES` 与 `OpenProcess` 时按 DACL 判定。

**命名发现先于通信。** 未命名的通道（pipe、socketpair、匿名 Section）只能靠继承或已建立的连接传递；跨"无血缘"进程必须先有名字（路径、Mach service 名、ALPC port 名）或先有能力（SCM_RIGHTS、port right、DuplicateHandle）。

**通信与同步是分离的维度。** 管道/socket 自带阻塞与背压；共享内存不自带同步，必须另配 futex/信号量/事件。所有"共享内存最快"的结论都以"同步成本自担"为前提。

**缓冲带来背压与排队。** 有界缓冲（pipe 容量、MQ 深度、Mach port queue 上限）把生产消费速率差转化为阻塞或丢消息；无界队列会把内存压力转化为 OOM。

**生命周期与引用计数是同一个问题的两面。** fd、port right、handle 都是引用计数句柄；最后关闭触发回收。持久性差异才是分歧点：System V IPC 内核持久，POSIX/Mach/NT 对象多随句柄或命名空间回收。

### 3.2 差异性（L0~L3 同层对照）

> 对照在结构化维度上进行；OOP 契约（COM、NSXPCConnection、GObject/DBus 绑定）为各系统框架层的局部补充，不构成内核层同构物。

| 层级 | Linux | XNU | NT |
|---|---|---|---|
| L0 内核架构 | 宏内核（单地址空间，服务在核内） | 混合：Mach + BSD + IOKit **同址**链接 | 混合：微内核式对象模型 + Executive 移入内核 |
| L1 句柄/命名空间 | fd + 文件系统（含 abstract）；System V key | port right 命名空间（每 task 一张）+ Mach service 名 | handle + 对象管理器目录 + 服务管理器 |
| L2 数据形态 | 字节流为主，MQ 为消息 | 结构化 Mach message（descriptor/OOL/port right） | 管道字节流 + ALPC/RPC 事务消息 |
| L3 安全模型 | UID/GID + capabilities + LSM + namespace | capability(port right) + MACF + 沙箱/code signing | ACL + 完整性级别 + AppContainer + 特权 |

**最关键的差异不在"消息怎么传"，而在"名字与能力如何绑定"。** Linux 把名字放在文件系统里，安全靠路径权限与 uid；XNU 把能力放进 port right，名字只是 launchd 引导时的查找入口；NT 把两者都纳入统一对象管理器目录，安全靠 ACL 与完整性级别。这意味着：Linux 上"能否连上"常由文件系统权限与命名空间决定；XNU 上"能否连上"由是否持有 send right 决定；NT 上由 ACL 与 token 决定。

**持久性策略的差异直接决定运维负担。** System V IPC 内核持久，容器与长期运行服务容易积累孤儿对象；XPC service 绑定客户端生命周期、launchd 按需启停；NT 服务由 SCM 托管并按恢复策略重启。三种模型的故障恢复语义互不兼容，迁移时不能只换 API。

### 3.3 差异成因

- **AT&T System V 与 BSD 路线分叉**：System V 提供 msg/sem/shm 三件套，BSD 提供 socketpair 与 Unix domain socket，Linux 两者都实现而 POSIX MQ 又叠在其上，造成"多套并存"。
- **Mach 微内核 IPC 性能代价导致服务回迁内核**：Mach 3.0 把 BSD 做成用户态服务器的做法在 Unix 负载上代价过高，NeXT/Apple 选择把 BSD 与 IOKit 链入同一内核地址空间；POSIX 热路径不走 Mach IPC。
- **XNU = Mach + BSD + IOKit 同址**：因此 Mach port 与 BSD fd 在同一内核中并存，出现"同一内核两种句柄语义"。
- **NT 受 Mach 影响后为性能把子系统移入内核**：NT 设计初期吸收 Mach 的端口/消息思想，随后将 Executive、对象管理器、I/O 管理器移入内核，ALPC 成为同机优化路径而非通用微内核 IPC。
- **POSIX 标准化与生态惯性**：pipe/fork/exec 语义被大量应用依赖，Linux 无法像微内核那样重画边界；Windows 则需维持 Win32 与 COM 的 ABI 兼容。
- **安全模型演进**：从 uid/权限位 → capability/LSM → code signing/entitlement/完整性级别/AppContainer，检查点从"路径"移向"端点与能力"。
- **硬件与设备形态变化**：多核、NUMA、异步 I/O 设备推动 io_uring/IOCP 这类"完成队列"模型；移动端与沙箱化推动"服务按需启动 + 对端代码签名校验"。

### 3.4 收敛趋势

1. **fd 化 / handle 化**：memfd、pidfd、io_uring 都把新能力挂在 fd 上；SCM_RIGHTS 让"传能力"替代"传名字"。
2. **能力化**：Mach port right、io_uring 的 registered fd、SECURITY_CAPABILITY、Windows 的受限 token 都在把"名字查找"换成"持有即有权"。
3. **结构化消息**：MIG、XPC、MIDL、D-Bus、io_uring SQE/CQE 都是类型化消息，取代裸字节流协议。
4. **特权隔离助手进程**：三系统都把高风险操作放进独立小进程，再以 IPC 暴露窄接口（见第 5 章）。
5. **异步环**：io_uring、IOCP、kqueue/dispatch 都把"提交-完成"解耦，减少系统调用与上下文切换。

---

## 4. 选择策略矩阵

### 4.1 决策树

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

### 4.2 场景 × 系统 × 推荐机制

| 场景 | Linux | macOS (XNU) | Windows (NT) |
|---|---|---|---|
| 大块数据 | memfd/shm + futex；`splice` 降拷贝 | Mach VM + OOL 内存；共享内存 + dispatch | File Mapping (Section) + Event/Mutex |
| 事件通知 | eventfd / signalfd / epoll | dispatch source / Mach notification | Event / Waitable Timer / IOCP |
| 请求响应 | Unix socket (seqpacket) / D-Bus | XPC connection（含 reply） | 命名管道（本地 req/resp）[4] / ALPC |
| 特权隔离助手 | D-Bus + polkit（服务侧 root helper） | XPC + LaunchDaemon | COM 本地服务 / ALPC + 服务进程 |
| 跨主机 | TCP / RPC 框架 | 高层网络框架 | RPC / 命名管道跨机 / mailslot（遗留） |
| GUI 集成 | D-Bus + 桌面门户（xdg-desktop-portal） | NSXPC + 应用组（App Group） | COM / AppService / 命名管道 |

### 4.3 1–5 分打分与象限

**打分端点定义**（每个维度 1 分端与 5 分端）：

| 维度 | 1 分端 | 5 分端 |
|---|---|---|
| 性能（吞吐/尾延迟） | 仅小消息、高延迟、每次系统调用多次拷贝 | 大块低延迟、可共享映射或异步环 |
| 维护成本（反向计分：分越高越省） | 需自管同步/生命周期/命名冲突，工具弱 | 由服务管理器托管、工具完善、语义清晰 |
| 隔离强度 | 无身份校验、命名空间共享、可被同 uid 冒充 | 代码签名/entitlement/完整性级别 + 沙箱 |
| 实现复杂度（反向计分：分越高越简单） | 直接 Mach trap / ALPC 原生 / 自管引用计数 | 高级 API（XPC、命名管道、D-Bus 绑定） |
| 可移植性 | 内核私有 API | POSIX/标准 |
| 演进风险（反向计分） | 已被官方劝退或遗留 | 官方推荐方向 |

**分组权重**：传输性能 30%（性能 20 + 可移植 10）；安全与隔离 30%（隔离 20 + 身份强度 10）；工程成本 25%（维护 10 + 实现 10 + 演进 5）；生态 15%（工具 8 + 标准化 7）。

**典型机制打分（1–5）**：

| 机制 | 性能 | 维护 | 隔离 | 实现 | 可移植 | 演进 | 加权总分（示意） |
|---|---|---|---|---|---|---|---|
|匿名管道|2|4|2|5|5|5|3.7|
|Unix domain socket|3|4|3|4|4|5|3.8|
|共享内存+同步|5|2|1|2|4|4|3.1|
|io_uring msg_ring|5|3|3|2|1|5|3.4|
|D-Bus+polkit|2|3|4|3|2|4|3.0|
|XPC (Mach service)|3|4|5|4|1|5|3.8|
|命名管道 (Win)|3|4|4|4|2|5|3.7|
|ALPC/RPC|4|2|4|1|1|4|2.9|

（中间渲染图存于 `raw/` 图渲染自检；正式成品图见本报告「图组」章节。）
*图 2：性能 × 维护/隔离成本象限。数据来源：基于官方原理的定性工程判断（非实测基准）[3][4][5]*

**三项强制扩展维打分说明**：E1 官方推荐度、E2 身份校验强度、E3 故障与生命周期托管为**强制项**，任一为 1 分的机制不得作为高隔离场景的推荐项（例如 Mailslot、System V IPC 裸用、注册表 IPC）。

**主观性声明**：以上分数是基于官方原理与定性比较的工程判断，**不含任何第三方实测性能数据**，不构成基准结论；不同业务权重下排序会变化。

### 4.4 反模式与迁移路径

| 反模式 | 为何是反模式 | 迁移路径 |
|---|---|---|
| 直接用 Mach IPC trap / MIG 手写端口 | Apple 明示不安全，强化运行时下会崩溃 | 迁到 XPC；必须用 MIG 时按官方安全约束重排描述符 |
| 用注册表/配置文件做 IPC | 权限与虚拟化影响可见性，非实时 | 命名管道或复用 COM/RPC 契约[4] |
| System V IPC 无命名空间清理 | 内核持久，孤儿对象累积 | POSIX shm/mq + memfd，或放入 IPC namespace |
| 共享内存不自持同步 | 读写撕裂、死锁 | 配 futex/Event/信号量，或改用消息传递 |
| 抽象 socket 无权限位 | 同机任意用户可连 | 改文件系统 socket + SO_PEERCRED/SCM_CREDENTIALS，或加 D-Bus 策略 |
| 大块数据走消息逐条拷贝 | 吞吐塌方 | 改共享映射 + 句柄/描述符传递 |
| 自造服务发现广播 | 命名冲突、权限缺失 | 用 launchd/systemd socket activation/SCM |

---

## 5. 典型场景对照与跨系统模式归纳

| 场景 | Linux | macOS | Windows | 跨系统模式 |
|---|---|---|---|---|
| 大块数据 | memfd + SCM_RIGHTS / shm | Mach OOL + VM map | Section + DuplicateHandle | 共享映射 + 小消息传递句柄 |
| 事件通知 | eventfd / epoll | dispatch source | Event / IOCP | 事件fd + 完成队列 |
| 请求响应 | Unix seqpacket / D-Bus | XPC reply | 命名管道 / ALPC | 绑定连接 + 类型化消息 |
| 特权隔离助手 | D-Bus + polkit | XPC + LaunchDaemon | COM 本地服务 / ALPC + Service | 窄接口 + 对端代码/令牌校验 |
| 跨主机 | TCP / RPC | 高层网络 | RPC / 命名管道跨机 | 显式序列化 + 超时重试 |
| GUI 集成 | xdg-desktop-portal | NSXPC / App Group | COM / AppService | 桌面会话内的能力化代理 |

**跨系统舍弃模式小结**：三系统共同舍弃的是"无命名、无身份、无生命周期托管"的裸通道作为长期架构：Linux 侧是 System V IPC 裸用与抽象 socket 无权限；Apple 侧是直接 Mach trap；Windows 侧是 DDE/NetDDE、Mailslot、注册表 IPC。

**乙型 6 条舍弃/弃用/受限事件**（D-W-01~03、D-M-01~02、D-L-01）的跨系统模式归纳；以下 6 步为各系统共有的通用消息流阶段，不是第 9 章事件清单：

1. 连接建立：命名解析 → 端点创建 → 权限检查（三系统一致）。
2. 消息发送：拷贝入内核缓冲或映射页 → 唤醒等待者。
3. 消息接收：阻塞/完成通知 → 拷贝出内核 → 交应用。
4. 对端退出：SIGPIPE/EPIPE（Linux）、XPC invalidation（macOS）、ERROR_BROKEN_PIPE（Windows）。
5. 服务重启：systemd/launchd/SCM 按策略重启，连接需重建。
6. 资源回收：引用计数归零 → 内核对象销毁；持久对象需显式删除。

---

## 6. 图形语法决策核验

### 6.1 基线、候选与四条判据

- **基线：Mermaid**（生态最通用、可内嵌 Markdown、CI 渲染方便）。
- **互补候选：PlantUML**（时序/状态语义最强、Teoz 提供 anchors/duration/nested boxes）、**Graphviz dot**（大规模静态拓扑与集群布局最稳）。
- 四条判据：① 语义完备性；② 标注承载力（能否承载单图 5 要素）；③ 规模布局可控（几十节点是否可读）；④ 可独立渲染（不依赖外部私有运行时）。

### 6.2 能力断言核验

| 断言 | 核验结果 | 官方 URL |
|---|---|---|
| Mermaid 原生支持 Packet、Sankey、XY、Requirement、Kanban、C4/Architecture/Block、Quadrant、Timeline | **成立**（官方 Gallery 列出 Architecture/Block/C4/Kanban/Packet/Quadrant/Sankey/Timeline/XY/Requirement 等） | https://mermaid.js.org/syntax/all-examples.html [7] |
| PlantUML Teoz 支持 anchors / duration / nested boxes | **成立**（Teoz pragma，`{start}<->{end}` 锚点区间、序列图嵌套框） | https://plantuml.com/teoz [8] |
| PlantUML 支持 JSON/YAML 图、Timing diagram | **成立**（官方语法页含 `json`/`yaml`/`timing`） | https://plantuml.com/json-diagram [9] |
| Graphviz 支持 cluster / rank / compound / record / HTML-like label | **成立**（`compound=true` 仅 dot；`shape=record`；HTML-like label 需 label 本身为 HTML 串） | https://graphviz.org/docs/attrs/compound/ [10]；https://graphviz.org/doc/info/shapes.html [11] |
| Mermaid 支持 swimlane | **部分成立**：由 flowchart subgraph 模拟，无原生泳道语法 | https://mermaid.js.org/syntax/flowchart.html [12] |

### 6.3 缺口 → 语法映射（7 行）

| 缺口 | 首选语法 | 理由 |
|---|---|---|
| 大规模静态拓扑（>40 节点、集群） | Graphviz dot | cluster/rank/compound 可控布局 |
| 精细时序与耗时标注 | PlantUML (Teoz) | anchors/duration/nested boxes |
| 报文/结构布局 | Mermaid Packet | 原生位域图 |
| 流程与决策 | Mermaid Flowchart | 基线、渲染最稳 |
| 象限/权衡 | Mermaid Quadrant | 原生图型 |
| 演进时间轴 | Mermaid Timeline | 原生图型 |
| 配置/数据快照 | Mermaid JSON/YAML | 原生图型 |

### 6.4 每机制族至少 1 张 Mermaid 主图（示意）

（正文正文示意已并入本档「图组」对应编号图，遵守 11.1 图与文字条目一一绑定、11.4 跨语法不重号。）

### 6.5 离候选决策登记理由

- **未选 SVG 手绘**：无法版本化与自动布局。
- **未选 D2/Excalidraw**：生态与 Markdown 内嵌支持弱，不满足"可独立渲染"的通用性要求。
- **Mermaid 作为默认基线**的理由：单一文件可渲染、CI 友好、图型覆盖最广；复杂时序才升级到 PlantUML。

### 6.6 单图标注 5 要素跨语法同义规则

| 要素 | Mermaid | PlantUML | Graphviz |
|---|---|---|---|
| 内核对象 | `participant K as Kernel` / `subgraph` | `participant`/`box` | `node [shape=record]` / `cluster` |
| 拷贝次数 | `Note over` 标注"拷贝N" | `note`/`{start}<->{end}` | `label="拷贝N"` / `xlabel` |
| 阻塞/唤醒点 | `Note over K: 阻塞` | `...` 延迟线 + note | 边 `style=dashed` + label |
| 权限检查点 | `Note over K: 权限检查` | `== 权限检查 ==` | 节点 `color=red,label="检查"` |
| 生命周期 | `Note over K: 引用计数` | `note` 生命周期 | `cluster` + `label` |

### 6.7 75 张图预算与 11 项必做队列图清单

**总量算术**：34（L1 主流程）+ 11（L2 消息队列）+ 14（L3 内核层）+ 4（导航）+ 10（比较/策略/演进）+ 2（机动）= **75，成立**。

**按文件分配**：18（文件 1 Windows）+ 26（文件 2 Linux）+ 18（文件 3 macOS）+ 13（文件 4 对比报告）= **75，成立**。
18/26/18/13（文件边界口径）与 34/11/14/16（层/类别口径）是**同一 75 的两种切分**，正式报告在 §制图规范与 §验收执行结果中同时登记两种汇总，各校验一次。

**11 项必做 L2 消息队列图清单（大纲 11.2 原口径）**：SysV mq、POSIX mq、Mach port、ALPC、D-Bus、io_uring SQ/CQ、Mailslot、XPC 消息队列、eventfd/signalfd、CFMessagePort、Binder；按文件分配 Windows 2 / Linux 6 / macOS 3，逐行登记见 `raw/2026-12-22_图库与逐行登记_自检_01.md`。

---

## 7. 官方参考资源 URL 全表核验（大纲 12.2.1~12.2.5）

| 编号 | 用途 | 核验 URL | 实际标题/状态 | 标注 |
|---|---|---|---|---|
| 12.2.1-1 | Linux man-pages 总入口 | https://www.kernel.org/doc/man-pages/ | man-pages 项目页 | 已命中 |
| 12.2.1-2 | pipe(7) | https://man7.org/linux/man-pages/man7/pipe.7.html | pipe(7) — Linux manual page | 已命中 |
| 12.2.1-3 | fifo(7) | https://www.kernel.org/doc/man-pages/online/pages/man7/fifo.7.html | fifo(7) | 已命中 |
| 12.2.1-4 | sysvipc(7) | https://www.kernel.org/doc/man-pages/online/pages/man7/svipc.7.html | sysvipc(7) | 已命中 |
| 12.2.1-5 | msgget(2) | https://man7.org/linux/man-pages/man2/msgget.2.html | msgget(2) | 已命中 |
| 12.2.1-6 | ipc(2) | https://man7.org/linux/man-pages/man2/ipc.2.html | ipc(2) | 已命中 |
| 12.2.1-7 | io_uring zc send | https://man.uex.se/3/io_uring_prep_sendmsg | io_uring_prep_sendmsg(3)（非 kernel.org 官方域，属镜像） | 待核验（建议替换为 https://manpages.debian.org/... 或 kernel.org 源码文档） |
| 12.2.2-1 | XPC 概览 | https://developer.apple.com/cn/documentation/xpc | XPC \| Apple Developer | 已命中 |
| 12.2.2-2 | Mach IPC 安全限制 | https://developer.apple.com/documentation/xcode/conforming-to-mach-ipc-security-restrictions | Conforming to Mach IPC security restrictions | 已命中 |
| 12.2.2-3 | XPC connections | https://developer.apple.com/documentation/xpc/xpc_services_connection_h | xpc_connection_t | 已命中 |
| 12.2.3-1 | Windows IPC 总览 | https://learn.microsoft.com/zh-cn/Windows/Win32/ipc/interprocess-communications | 进程间通信 | 已命中 |
| 12.2.3-2 | Win 应用 IPC 指引 | https://learn.microsoft.com/zh-tw/windows/apps/develop/communication/interprocess-communication | 處理序之間通訊 (IPC) | 已命中 |
| 12.2.3-3 | Win11 版本信息 | https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information | Windows 11 版本信息 | 已命中 |
| 12.2.4-1 | polkit | https://www.freedesktop.org/software/polkit/docs/latest/polkit.8.html | polkit(8) | 已命中 |
| 12.2.5-1 | Mermaid Gallery | https://mermaid.js.org/syntax/all-examples.html | Examples Gallery | 已命中 |
| 12.2.5-2 | PlantUML Teoz | https://plantuml.com/teoz | Teoz | 已命中 |
| 12.2.5-3 | Graphviz compound | https://graphviz.org/docs/attrs/compound/ | compound | 已命中 |
| 12.2.5-4 | Graphviz dotguide | https://graphviz.org/pdf/dotguide.pdf | Drawing graphs with dot | 已命中 |
| 12.2.5-5 | macOS 版本页 | https://support.apple.com/zh-cn/109033 | 确定你的 Mac 使用的是哪个 macOS 版本 | 已命中（显示 27.3.1） |

**证据标注格式（12.3/12.4）**：`[S|官方规范|URL]`、`[A|官方实现|URL]`、`[B|官方社区|URL]`、`[C|学术旁证|URL]`；推断性内容标注为"【判断】"并说明成立条件；未确认内容标注"【待验证】"。

---

## 引用来源

[1] https://support.apple.com/zh-cn/109033
> 下面是每个 Mac 操作系统的最新版本...macOS 27 Golden Gate 27.3.1

[2] https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information?culture=zh-cn&country=cn
> 最新版本 26H2 正式发布频道 2026-09-29

[3] https://developer.apple.com/documentation/xcode/conforming-to-mach-ipc-security-restrictions?changes=__9_11
> Mach ports represent low-level inter-process communication (IPC) capabilities... Use XPC instead of Mach IPC traps.

[4] https://learn.microsoft.com/zh-tw/windows/apps/develop/communication/interprocess-communication
> 若要在兩個一般全信任桌面應用程式之間通訊,請先以本地請求/回應協定的命名管線開始,或重複使用現有的 COM 或 RPC 合約。

[5] https://learn.microsoft.com/zh-cn/Windows/Win32/ipc/interprocess-communications
> 广播到域上所有 mailslot 的邮件不能超过 400 字节

[6] https://man.uex.se/3/io_uring_prep_sendmsg
> io_uring_prep_sendmsg_zc... prepares a zerocopy sendmsg request... report the number of bytes copied rather than sent with zero copy.

[7] https://mermaid.js.org/syntax/all-examples.html
> Architecture DiagramBlock DiagramC4 Diagram... Packet Diagram... Quadrant Chart... Sankey Diagram... Timeline Diagram... XY Chart

[8] https://plantuml.com/teoz
> Anchors and Duration... Nested boxes for sequence diagrams

[9] https://plantuml.com/json-diagram
> JSON diagram / YAML diagram / Timing diagram

[10] https://graphviz.org/docs/attrs/compound/
> compound: 如果为真,则允许集群之间的边... 仅限 dot。

[11] https://graphviz.org/pdf/dotguide.pdf
> Record-based nodes... shapes record and Mrecord... HTML-like label

[12] https://mermaid.js.org/syntax/flowchart.html
> Swimlanes: Mermaid supports swimlane-style layouts using subgraphs in flowcharts.

[13] https://www.kernel.org/doc/man-pages/online/pages/man7/fifo.7.html
> The kernel maintains exactly one pipe object for each FIFO special file

[14] https://man7.org/linux/man-pages/man2/msgget.2.html
> msgget() returns the message queue identifier... Upon creation... permissions... same format as open(2).

[15] https://www.freedesktop.org/software/polkit/docs/latest/polkit.8.html
> polkit — Authorization Manager

[16] https://developer.apple.com/cn/documentation/xpc?changes=_9
> launchd 系统守护程序管理这些服务,按需启动它们,在空闲时关闭它们,并在它们崩溃时重新启动它们。

---

## 官方参考资源 URL 全表（唯一权威来源池，单点维护）

| 文档/主题 | URL | 级别 | 用途 | 核验状态 |
|---|---|---|---|---|
| 进程间通信（Win32 IPC 总览，官方机制清单） | https://learn.microsoft.com/zh-cn/Windows/Win32/ipc/interprocess-communications | S 已命中 | 2.x 谱系总表主依据 | 已命中 |
| Interprocess communications（英文版） | https://learn.microsoft.com/en-us/windows/win32/ipc/interprocess-communications | S 待核验 | 英文术语与机制名对齐 | 待核验（正式调研阶段按锚点逐条复核） |
| 进程间通信 - Win32 apps（旧版中文） | https://msdn.microsoft.com/zh-cn/library/aa365574.aspx | S 已命中 | Mailslot/管道/RPC 语义 | 重定向可用，非规范 → 规范入口 `interprocess-communications` |
| Interprocess communication（Windows App SDK 选型） | https://learn.microsoft.com/en-us/windows/apps/develop/communication/interprocess-communication | S 已命中 | 6.x 策略矩阵、AppContainer 约束 | 已命中 |
| 處理序之間通訊（繁中版） | https://learn.microsoft.com/zh-tw/windows/apps/develop/communication/interprocess-communication | S 已命中 | 命名管道/COM/共享内存/RPC/Loopback/App Services/Filesystem/Registry 选型 | 已命中 |
| Communication（Windows 应用通信功能总览） | https://learn.microsoft.com/en-us/windows/apps/develop/communication | S 已命中 | 2.x 桌面应用通信能力边界 | 已命中 |
| Windows 應用程式的通訊功能（繁中版） | https://learn.microsoft.com/zh-tw/windows/apps/develop/communication/ | S 已命中 | 完全信任/包标识口径 | 已命中 |
| Mailslots | https://learn.microsoft.com/en-us/Windows/win32/ipc/mailslots | S 已命中 | 数据报广播、无送达确认语义 | 已命中 |
| 创建 Mailslot | https://learn.microsoft.com/zh-cn/Windows/win32/ipc/creating-a-mailslot | S 已命中 | Mailslot 服务端对象 | 已命中 |
| 命名管道 | https://msdn.microsoft.com/zh-cn/aa365590 | S 已命中 | 命名管道实例、双工、跨机与安全 | 已命中 |
| 管理 DDE 共用（网络 DDE 不再支持） | https://learn.microsoft.com/zh-tw/windows/win32/ipc/managing-dde-shares | S 已命中 | 甲型简表：Vista 起 NDDE_NOT_IMPLEMENTED | 已命中 |
| 已移除或不再开发的功能（远程 Mailslots 不再支持） | https://learn.microsoft.com/zh-hk/windows-server/get-started/removed-deprecated-features-windows-server-2019 | S 已命中 | 乙型第 1 条：Server 2025 不再支持及理由 | 已迁移/内容泛化 → 现行页 `removed-features-19?tabs=ws25`（措辞「已弃用」） |
| The beginning of the end of Remote Mailslots | https://techcommunity.microsoft.com/t5/excel/excel/m-p/3762048 | B 已命中 | 乙型第 1 条：Insider Build 25314 默认禁用、SMB1 依赖 | 错误 → 替换为 filecab 博客真实 URL（见下方新增条目） |
| 旧版应用的 AppContainer | https://technet.microsoft.com/en-us/library/mt595897 | S 已命中 | 乙型第 3 条：AppContainer 起源与隔离 | 已命中 |
| 启动 AppContainer | https://msdn.microsoft.com/zh-cn/mt595905 | S 已命中 | AppContainer 令牌与对象命名空间 | 已命中 |
| Windows 11 版本信息（26H2/26H1/25H2/24H2/23H2） | https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information | S 已命中 | 8.1 版本轴终点与服务终止日期 | 已命中 |
| XPC（英文） | https://developer.apple.com/documentation/xpc | S 已命中 | 4.x XPC 服务类型、launchd 托管、listener/session | 已命中 |
| XPC（中文） | https://developer.apple.com/cn/documentation/xpc?changes=_9 | S 已命中 | 中文术语对齐、可用性版本标注 | 已命中 |
| XPC connections | https://developer.apple.com/documentation/xpc/xpc-connections | S 已命中 | 连接生命周期、消息、对端信息 API | 已命中 |
| XPC connections（ObjC 变体） | https://developer.apple.com/documentation/xpc/xpc-connections?changes=l_4&language=objc | S 已命中 | 代码签名要求系列 API、中断/失效错误 | 已命中 |
| NSXPCConnection（中文） | https://developer.apple.com/cn/documentation/foundation/nsxpcconnection?changes=311 | S 已命中 | 10.8+ 可用性、连接状态与 machServiceName | 已命中 |
| NSXPCConnection（英文） | https://developer.apple.com/documentation/foundation/nsxpcconnection | S 待核验 | 双向通道与远程对象代理术语 | 待核验（正式调研阶段按锚点逐条复核） |
| Distributed Objects Support | https://developer.apple.com/documentation/foundation/distributed-objects-support | S 已命中 | 乙型第 4 条：Deprecated/Legacy 官方标记 | 已命中 |
| NSConnection | https://developer.apple.com/documentation/foundation/nsconnection | S 已命中 | 分布式对象端口名字服务与弃用条目 | 已命中 |
| Port（中文） | https://developer.apple.com/cn/documentation/foundation/port?changes=_6_2 | S 已命中 | NSPort/PortMessage/Mach 消息委托 | 已命中 |
| Mach Overview | https://developer-rno.apple.com/library/archive/documentation/Darwin/Conceptual/KernelProgramming/Mach/Mach.html | S 已命中 | Mach 消息队列、port right、MIG、RPC 对象、信号量/通知/锁、XNU 混合内核 | 镜像域名 → 改 `developer.apple.com` 归档路径 |
| Kernel and Device Drivers Layer（OS X Technology Overview） | https://developer.apple.com/library/archive/documentation/MacOSX/Conceptual/OSX_Technology_Overview/SystemTechnology/SystemTechnology.html | S 已命中 | XPC 与 App Sandbox 特权分离定位、Mach 3.0 基础 | 已命中 |
| Creating XPC Services | https://developer.apple.com/library/mac/documentation/macosx/conceptual/BPSystemStartup/Chapters/CreatingXPCServices.html | S 已命中 | 10.7/10.8 双 API 分界、XPC 服务私有性与沙箱 | 已命中 |
| XPC and App-to-App Communication（Dev Forums, Quinn） | https://developers.apple.com/forums/thread/715338 | B 已命中 | bootstrap namespace 树、XPC 包装 Mach messaging、具名端点注册 | 已命中 |
| Protect your Mac app with environment constraints（WWDC23） | https://developers.apple.com/videos/play/wwdc2023/10266 | B 已命中 | Ventura 启动约束、Sonoma 环境约束与责任进程 | 已命中 |
| 确定你的 Mac 使用的是哪个 macOS 版本 | https://support.apple.com/zh-cn/HT201260 | S 已命中 | 8.2 版本轴：10.0~27 全量版本与最新补丁号 | 仍有效，跳转现行 ID 109033（最新 27.3.1） |
| pipe(7) | https://man7.org/linux/man-pages/man7/pipe.7.html | S 已命中 | 字节流、无消息边界、PIPE_BUF 原子性、容量版本演进、SIGPIPE | 已命中 |
| shm_overview(7) | https://man7.org/linux/man-pages/man7/shm_overview.7.html | S 已命中 | POSIX 共享内存、内核持久、须配信号量、/dev/shm | 已命中 |
| mq_overview(7) | https://man7.org/linux/man-pages/man7/mq_overview.7.html | S 结构推定待核验 | POSIX 消息队列优先级、/somename、2.6.6 起、CONFIG_POSIX_MQUEUE | 待核验（正式调研阶段按锚点逐条复核） |
| fifo(7) | https://man7.org/linux/man-pages/man7/fifo.7.html | S 结构推定待核验 | 命名管道文件系统语义 | 待核验（正式调研阶段按锚点逐条复核） |
| sem_overview(7) | https://man7.org/linux/man-pages/man7/sem_overview.7.html | S 结构推定待核验 | POSIX 信号量 | 待核验（正式调研阶段按锚点逐条复核） |
| unix(7) | https://man7.org/linux/man-pages/man7/unix.7.html | S 结构推定待核验 | AF_UNIX、SCM_RIGHTS、对端凭据 | 待核验（正式调研阶段按锚点逐条复核） |
| epoll(7) | https://man7.org/linux/man-pages/man7/epoll.7.html | S 结构推定待核验 | 统一事件面 | 待核验（正式调研阶段按锚点逐条复核） |
| socket(7) | https://man7.org/linux/man-pages/man7/socket.7.html | S 结构推定待核验 | Internet 套接字跨主机 | 待核验（正式调研阶段按锚点逐条复核） |
| signal(7) | https://man7.org/linux/man-pages/man7/signal.7.html | S 结构推定待核验 | 信号递送语义 | 待核验（正式调研阶段按锚点逐条复核） |
| ipc_namespaces(7) | https://man7.org/linux/man-pages/man7/ipc_namespaces.7.html | S 结构推定待核验 | 乙型第 6 条：SysV/POSIX IPC 隔离 | 待核验（正式调研阶段按锚点逐条复核） |
| namespaces(7) / cgroups(7) / capabilities(7) | https://man7.org/linux/man-pages/man7/namespaces.7.html 、 https://man7.org/linux/man-pages/man7/cgroups.7.html 、 https://man7.org/linux/man-pages/man7/capabilities.7.html | S 结构推定待核验 | 容器/发行版差异归因 | 待核验（正式调研阶段按锚点逐条复核） |
| pipe(2) / socketpair(2) / mmap(2) / poll(2) | https://man7.org/linux/man-pages/man2/pipe.2.html 、 https://man7.org/linux/man-pages/man2/socketpair.2.html 、 https://man7.org/linux/man-pages/man2/mmap.2.html 、 https://man7.org/linux/man-pages/man2/poll.2.html | S 结构推定待核验 | 系统调用层原理 | 待核验（正式调研阶段按锚点逐条复核） |
| eventfd(2) / signalfd(2) / timerfd_create(2) / memfd_create(2) / pidfd_open(2) | https://man7.org/linux/man-pages/man2/eventfd.2.html 、 https://man7.org/linux/man-pages/man2/signalfd.2.html 、 https://man7.org/linux/man-pages/man2/timerfd_create.2.html 、 https://man7.org/linux/man-pages/man2/memfd_create.2.html 、 https://man7.org/linux/man-pages/man2/pidfd_open.2.html | S 结构推定待核验 | fd 化原语与 pidfd | 待核验（正式调研阶段按锚点逐条复核） |
| msgget(2) / msgsnd(2) / msgrcv(2) / shmget(2) / semget(2) | https://man7.org/linux/man-pages/man2/msgget.2.html 、 https://man7.org/linux/man-pages/man2/msgsnd.2.html 、 https://man7.org/linux/man-pages/man2/msgrcv.2.html 、 https://man7.org/linux/man-pages/man2/shmget.2.html 、 https://man7.org/linux/man-pages/man2/semget.2.html | S 结构推定待核验 | System V IPC 三件套 | 待核验（正式调研阶段按锚点逐条复核） |
| seccomp(2) / clone(2) / cmsg(3) | https://man7.org/linux/man-pages/man2/seccomp.2.html 、 https://man7.org/linux/man-pages/man2/clone.2.html 、 https://man7.org/linux/man-pages/man3/cmsg.3.html | S 结构推定待核验 | 受限事件、进程创建、附属数据 | 待核验（正式调研阶段按锚点逐条复核） |
| io_uring_setup(2)（kernel.org 在线手册） | https://www.kernel.org/doc/man-pages/online/pages/man2/io_uring_setup.2.html | S 已命中 | io_uring 各 SETUP 标志的可用内核版本窗口 | 已命中 |
| Linux man-pages 项目 | https://www.kernel.org/doc/man-pages/ | S 已命中 | man-pages 版本与项目入口 | 已命中 |
| Linux 内核文档索引 | https://www.kernel.org/doc/Documentation/ | S 已命中 | 内核文档总入口 | 旧入口 → 同时给 `doc/html/latest` 与具体 `.html` 页面 |
| Linux 内核文档（latest） | https://www.kernel.org/doc/html/latest/ | S 结构推定待核验 | io_uring、命名空间、进程管理文档 | 待核验（正式调研阶段按锚点逐条复核） |
| man-pages Git 仓库 | https://git.kernel.org/pub/scm/docs/man-pages/man-pages.git/tree/ | A 已命中 | 手册源文件与 fifo.7 等原文 | 已命中 |
| The Linux Kernel Archives | https://www.kernel.org/ | S 结构推定待核验 | 8.3 内核版本轴 | 待核验（正式调研阶段按锚点逐条复核） |
| Linux kernel 源码 | https://github.com/torvalds/linux | A 结构推定待核验 | L3 内核实现层源码依据 | 待核验（正式调研阶段按锚点逐条复核） |
| XNU 源码（Apple OSS Distributions） | https://github.com/apple-oss-distributions/xnu | A 结构推定待核验 | Mach IPC / XNU 内核实现依据 | 待核验（正式调研阶段按锚点逐条复核） |
| D-Bus Specification | https://dbus.freedesktop.org/doc/dbus-specification.html | S 已命中 | 消息格式、类型系统、总线名、激活、认证、传输、术语表 | 已命中 |
| What is D-Bus? | https://www.freedesktop.org/wiki/Software/dbus/ | S 已命中 | 系统/会话总线、按需启动、绑定与实现 | 已命中 |
| systemd 官方站 | https://systemd.io/ | A 结构推定待核验 | sd-bus、socket 激活、pidfd 化追踪 | 待核验（正式调研阶段按锚点逐条复核） |
| dbus-broker 官方仓库 | https://github.com/bus1/dbus-broker | A 结构推定待核验 | 10.x D-Bus 实现分化 | 待核验（正式调研阶段按锚点逐条复核） |
| POSIX.1-2017（The Open Group） | https://pubs.opengroup.org/onlinepubs/9699919799/ | S 结构推定待核验 | POSIX IPC 标准依据 | 待核验（正式调研阶段按锚点逐条复核） |
| Operating Systems: Three Easy Pieces | https://ostep.org/ | C 已命中 | 原理与成因旁证（非结论依据） | 已命中 |
| Mermaid 官方文档 | https://mermaid.js.org/ | S 结构推定待核验 | 11.x 默认基线图型语法 | 待核验（正式调研阶段按锚点逐条复核） |
| Mermaid Help Center: Diagram types and features | https://mermaid-25331.zendesk.com/hc/en-us/articles/51208823806611 | S 已命中 | 原生图型清单、subgraph 泳道、click 超链接 | 已命中 |
| PlantUML 官方站 | https://plantuml.com/ | S 已命中 | UML/非 UML 图型、布局引擎、Teoz | 已命中 |
| PlantUML 语言参考指引（中文 PDF） | http://pdf.plantuml.net/PlantUML_Language_Reference_Guide_zh.pdf | S 已命中 | 序列图等语法细则 | 已命中 |
| PlantUML 官方仓库 | https://github.com/plantuml/plantuml | A 已命中 | 支持图型清单与渲染说明 | 已命中 |
| Graphviz Documentation | https://graphviz.org/documentation/ | S 已命中 | DOT 语言、布局、属性、输出格式总入口 | 已命中 |
| Graphviz dot layout | https://www.graphviz.org/docs/layouts/dot/ | S 已命中 | rank/cluster/compound 层次布局 | 已命中 |
| DOT Language | http://graphviz.gitlab.io/doc/info/lang.html | S 已命中 | digraph、cluster 子图、属性继承、UTF-8 | 已命中 |
| Graphviz Attributes | https://graphviz.org/doc/info/attrs.html | S 结构推定待核验 | rankdir/ordering/HTML-like label 等属性 | 待核验（正式调研阶段按锚点逐条复核） |
| WSL 官方文档 | https://learn.microsoft.com/en-us/windows/wsl/ | S 结构推定待核验 | WSL1/WSL2 分层标注 | 待核验（正式调研阶段按锚点逐条复核） |
| Ubuntu 官方文档 | https://help.ubuntu.com/ | S 结构推定待核验 | Ubuntu 20+ 内核/组件口径 | 待核验（正式调研阶段按锚点逐条复核） |
| Red Hat 官方文档 | https://access.redhat.com/documentation/ | S 结构推定待核验 | RHEL 口径 | 待核验（正式调研阶段按锚点逐条复核） |
| Debian 官方文档 | https://www.debian.org/doc/ | S 结构推定待核验 | Debian 口径 | 待核验（正式调研阶段按锚点逐条复核） |
| CentOS 官方站 | https://www.centos.org/ | S 结构推定待核验 | CentOS 口径 | 待核验（正式调研阶段按锚点逐条复核） |
| 银河麒麟官方站 | https://www.kylinos.cn/ | S 待核验（若无 S/A 级官方文档则标「待验证/未确认」） | 10.4 证据可得性说明 | 待核验（正式调研阶段按锚点逐条复核） |
| Docker 官方文档 | https://docs.docker.com/ | S 结构推定待核验 | 容器镜像与命名空间/seccomp 默认策略 | 待核验（正式调研阶段按锚点逐条复核） |
| Kubernetes 官方文档 | https://kubernetes.io/docs/ | S 结构推定待核验 | 云原生容器场景 | 待核验（正式调研阶段按锚点逐条复核） |
| Open Container Initiative | https://opencontainers.org/ | S 结构推定待核验 | OCI 镜像/运行时规范入口 | 待核验（正式调研阶段按锚点逐条复核） |
| OCI Runtime Spec | https://github.com/opencontainers/runtime-spec | A 结构推定待核验 | 容器 IPC 命名空间与默认能力 | 待核验（正式调研阶段按锚点逐条复核） |

### 正式调研新增/替换条目（回填 12.2 来源池，仍单点维护）

| 锚点编号 | 文档/主题 | URL | 级别 | 用途 |
|---|---|---|---|---|
| S-W-N1 | Windows Server 移除/弃用功能（现行页，WS2025 选项卡） | https://learn.microsoft.com/zh-cn/windows-server/get-started-19/removed-features-19?tabs=ws25 | S | 乙型 D-W-01「已弃用」官方措辞 |
| B-W-N2 | The beginning of the end of Remote Mailslots | https://techcommunity.microsoft.com/blog/filecab/the-beginning-of-the-end-of-remote-mailslots-as-part-of-windows-insider/3762048 | B | 乙型 D-W-01 时间线与错误 3025 |
| S-W-N3 | Sharing named objects（AppContainer） | https://learn.microsoft.com/en-in/windows/apps/develop/communication/sharing-named-objects | S | 乙型 D-W-03 独立对象命名空间 |
| S-M-N4 | 确定你的 Mac 使用的是哪个 macOS 版本（现行 ID） | https://support.apple.com/zh-cn/109033 | S | 8.2 版本轴：27.3.1 与各补丁号 |
| S-M-N5 | Mach Overview（规范域名归档页） | https://developer.apple.com/library/archive/documentation/Darwin/Conceptual/KernelProgramming/Mach/Mach.html | S | Mach port/rights/MIG/XNU 混合内核 |
| S-M-N6 | xpc_connection_set_peer_code_signing_requirement | https://developer.apple.com/documentation/xpc/xpc_connection_set_peer_code_signing_requirement(_:_:) | S | macOS 12.0+ 代码签名要求 |
| S-M-N7 | NSXPCConnection setCodeSigningRequirement | https://developer.apple.com/cn/documentation/foundation/nsxpcconnection/setcodesigningrequirement(_:) | S | macOS 13.0+ |
| S-M-N8 | xpc_connection_set_peer_requirement | https://developer.apple.com/br/documentation/xpc/xpc_connection_set_peer_requirement | S | macOS 26.0+ requirement 对象 |
| B-M-N9 | Validating Signature Of XPC Process（Dev Forums） | https://developer.apple.com/forums/thread/681053 | B | 四级时间线与 audit token/SecCode 讨论 |
| S-M-N10 | Conforming to Mach IPC security restrictions | https://developer.apple.com/documentation/xcode/conforming-to-mach-ipc-security-restrictions | S | 官方「用 XPC 而非 Mach IPC trap」 |
| S-L-N11 | pidfd_open(2) / pidfd_getfd(2)（kernel.org 在线手册） | https://www.kernel.org/doc/man-pages/online/pages/man2/pidfd_open.2.html 、 https://www.kernel.org/doc/man-pages/online/pages/man2/pidfd_getfd.2.html | S | 5.3/5.6/5.10/6.9 版本锚点 |
| S-L-N12 | mq_overview(7) | https://www.kernel.org/doc/man-pages/online/pages/man7/mq_overview.7.html | S | 2.6.6、CONFIG_POSIX_MQUEUE、优先级 |
| S-C-N13 | Mermaid Examples / PlantUML Teoz / Graphviz compound | https://mermaid.js.org/syntax/all-examples.html 、 https://plantuml.com/teoz 、 https://graphviz.org/docs/attrs/compound/ | S | 图形语法能力基线核验 |
| S-A-N14 | Windows 11 版本信息（26H2/26H1） | https://learn.microsoft.com/zh-cn/windows/release-health/windows11-release-information | S | 26H2 2026-09-29、26H1 新设备轴 |

锚点编号体系：`<级别>-<档前缀>-<序号>`（如 `S-W-03`、`A-L-11`、`B-M-02`），新增条目用 `N` 前缀区分；三份系统档仅引用编号，不复制 URL 列表。正式报告不引用 `raw/` 路径作为结论依据。

---

## 图预算规范与逐行登记（11.x / 14.5）

总量 75 张；按文件 18/26/18/13；按层 34/11/14/4/10/2；语法 Mermaid 53 / PlantUML 2 / Graphviz 20。

7 行缺口→语法映射（大纲 11.3）：①消息队列内部结构→Graphviz DOT；②队列时序→Mermaid sequenceDiagram，复杂分支/持续期→PlantUML Sequence (Teoz)；③框架层对象模型/IDL→PlantUML Class/Object；④消息字典→PlantUML JSON/YAML；⑤跨层架构/命名空间树/大规模谱系→Graphviz dot；⑥版本 timeline/象限/决策树/一般流程与状态→Mermaid 原生；⑦复杂状态迁移→Mermaid stateDiagram-v2，状态+时序混排→PlantUML State + Timing。

制图硬规范：单图标注 5 要素；5 要素跨语法同义规则统一线型/颜色/文字前缀；代码块语言标签显式标 `mermaid`/`plantuml`/`dot`；甲型与遗留只到 L2、不配 L3 图；离候选决策登记理由且不替代机制族 Mermaid 主图。逐行登记表与全部代码块见 `raw/2026-12-22_图库与逐行登记_自检_01.md`（正式报告结论不以 raw 为依据）。

---

## 图组（本档 13 张，编号与关键标注要素）

> 单图标注 5 要素：内核对象、拷贝次数、阻塞/唤醒点、权限检查点、生命周期；跨语法同义规则见《三大系统IPC原理对比专题报告.md》§制图规范。

### 比较/策略/演进

#### G-C-01｜分层总览（L0~L3 同层对照）｜语法 `mermaid`｜范式 `结构化`

关键标注要素：分层总览/对照

```mermaid
flowchart TB
  subgraph A["L0 场景层（纯结构化）"]
    A1["进程隔离 → IPC 需求"]
  end
  subgraph B["L1 接口层（结构化为主 + OOP 契约局部补充）"]
    B1["Linux: fd / POSIX 名字"]; B2["macOS: port right / XPC"]; B3["Windows: handle / 对象管理器"]
  end
  subgraph C["L2 系统抽象层（结构化+OOP 混合）"]
    C1["命名空间/权限域/能力"]; C2["按需启动与服务托管"]
  end
  subgraph D["L3 内核实现层（纯结构化）"]
    D1["内核对象/队列"]; D2["拷贝/共享映射"]; D3["等待队列与调度"]
  end
  A1 --> B1 & B2 & B3 --> C1 --> C2 --> D1 --> D2 --> D3
  NOTE["图 G-C-01｜分层总览｜5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期｜对照在结构化维度上进行"]
```

#### G-C-02｜选择决策树｜语法 `mermaid`｜范式 `结构化`

关键标注要素：决策树/选择策略

```mermaid
flowchart TD
  A["跨主机?"] -->|是| B["TCP/RPC/gRPC；Windows 可用命名管道跨机 UNC 路径"]
  A -->|否| C{"数据规模"}
  C -->|大块低延迟| D["共享映射 + 同步原语：memfd / Mach OOL / NT Section"]
  C -->|小中块| E{"需要消息边界?"}
  E -->|否| F["字节流：pipe / AF_UNIX / 命名管道"]
  E -->|是| G{"身份/沙箱校验要求"}
  G -->|高| H["XPC+MIG / ALPC+COM / D-Bus+polkit"]
  G -->|一般| I["AF_UNIX SEQPACKET / POSIX MQ / 命名管道消息模式"]
  D --> J{"生命周期托管"}
  H --> J; I --> J; F --> J
  J -->|系统服务| K["launchd / systemd / SCM"]
  J -->|随客户端| L["XPC service / socket activation / COM 本地服务器"]
  NOTE["图 G-C-02｜选择决策树｜拷贝次数/权限检查点/生命周期见各系统档 L3 图组"]
```

#### G-C-03｜性能 × 维护成本象限矩阵｜语法 `mermaid`｜范式 `结构化`

关键标注要素：象限矩阵/1-5 分

```mermaid
quadrantChart
    title 图 G-C-03｜性能 × 维护成本象限（1–5 分工程判断，非实测基准）
    x-axis "维护成本低(1)" --> "维护成本高(5)"
    y-axis "性能低(1)" --> "性能高(5)"
    quadrant-1 "高成本高性能：共享内存/io_uring/ALPC"
    quadrant-2 "低成本高性能：AF_UNIX/命名管道/XPC"
    quadrant-3 "低成本低性能：剪贴板/窗口消息/注册表交换"
    quadrant-4 "高成本低性能：裸 SysV IPC/Mailslot/DO"
    "XPC": [0.30, 0.65]
    "命名管道": [0.32, 0.60]
    "AF_UNIX": [0.28, 0.62]
    "共享内存+同步": [0.80, 0.92]
    "io_uring msg_ring": [0.70, 0.90]
    "ALPC/RPC": [0.78, 0.75]
    "D-Bus+polkit": [0.62, 0.42]
    "Mailslot": [0.72, 0.20]
```

#### G-C-04｜Windows 版本 timeline｜语法 `mermaid`｜范式 `结构化`

关键标注要素：版本 timeline

```mermaid
timeline
    title 图 G-C-04｜Windows 版本 timeline（数据截至 2026-12-22）
    "Windows 7 / 2008R2" : 传统 IPC 基线
    "Windows 8 / 2012" : AppContainer 引入；回环与命名对象命名空间隔离
    "Windows 10 / 2016-2019" : SMB1 默认禁用；AF_UNIX Insider 17063 起
    "Windows 11 21H2-24H2 / 2022-2025" : Insider Build 25314 起 Remote Mailslots 默认禁用
    "25H2 (2025-09-30)" : 就地更新轴
    "26H1 (2026-02-10)" : 新设备轴，非就地更新
    "26H2 (2026-09-29)" : 正式发布频道，当前 26300.10253
```

#### G-C-05｜Linux 内核版本 timeline｜语法 `mermaid`｜范式 `结构化`

关键标注要素：版本 timeline

```mermaid
timeline
    title 图 G-C-05｜Linux 内核版本 timeline（以特性进入主线为准）
    "2.6" : epoll_create
    "2.6.6" : POSIX MQ（CONFIG_POSIX_MQUEUE）
    "2.6.22 / 2.6.25" : eventfd/signalfd；timerfd
    "2.6.30" : POSIX MQ 纳入 IPC namespace
    "3.17" : memfd_create
    "5.1" : io_uring
    "5.3 / 5.6 / 5.10" : pidfd_open / pidfd_getfd / PIDFD_NONBLOCK
    "6.9" : PIDFD_THREAD / pidfs；6.5 无官方 S/A 依据
```

#### G-C-06｜macOS 版本 timeline｜语法 `mermaid`｜范式 `结构化`

关键标注要素：版本 timeline

```mermaid
timeline
    title 图 G-C-06｜macOS 版本 timeline（数据截至 2026-12-22）
    "10.7 Lion" : XPC C API 引入
    "10.8 Mountain Lion" : NSXPCConnection 引入
    "10.11 El Capitan" : SIP
    "11 Big Sur" : 统一版本号起点
    "12 Monterey" : xpc_connection_set_peer_code_signing_requirement (12.0)
    "13 Ventura" : NSXPCConnection setCodeSigningRequirement (13.0) / 启动约束
    "14 Sonoma" : 环境约束；14.4 lightweight code requirement
    "26 Tahoe" : 与年份对齐的统一版本号
    "27 Golden Gate" : 27.3.1（官方支持页最新）；peer requirement 对象 26.0+
```

#### G-C-07｜架构差异对照｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：架构差异与命名空间包含关系需 cluster/rank；按 11.3 第 5 行切 Graphviz

关键标注要素：架构差异/命名空间

```dot
digraph G_C_07 {
  rankdir=LR; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-C-07｜架构差异对照｜范式：结构化｜对照在结构化维度上进行";
  subgraph cluster_linux { label="Linux 宏内核"; style=dashed; color="#36c";
    node [shape=record];
    l1 [label="{内核同址服务|VFS/网络/驱动}"];
    l2 [label="{端点：fd|命名空间：路径/abstract|安全：DAC+capability+LSM+ns}"];
    l1 -> l2;
  }
  subgraph cluster_xnu { label="XNU 混合内核"; style=dashed; color="#c33";
    node [shape=record];
    x1 [label="{Mach 3.0 + BSD + IOKit 同址|port/fd 双栈}"];
    x2 [label="{端点：port right|命名空间：launchd 引导|安全：capability+MACF+代码签名}"];
    x1 -> x2;
  }
  subgraph cluster_nt { label="NT 混合内核"; style=dashed; color="#393";
    node [shape=record];
    n1 [label="{Executive 移入内核|对象管理器/IO 管理器}"];
    n2 [label="{端点：handle|命名空间：对象管理器目录|安全：DACL+IL+AppContainer}"];
    n1 -> n2;
  }
  l2 -> x2 [style=dotted,label="同层(L1/L2)对照：不跨层硬比"]; x2 -> n2 [style=dotted];
  cp [shape=box,style=filled,fillcolor="#ffe4e1",label="权限检查点：端点建立或消息入队"];
  lf [shape=box,style=filled,fillcolor="#e9f7e9",label="生命周期：内核持久 / launchd / SCM"];
  cp -> l2; cp -> x2; cp -> n2; lf -> l2; lf -> x2; lf -> n2;
}
```

#### G-C-08｜故障模式与生命周期托管（时序+持续期）｜语法 `plantuml`｜范式 `结构化`

> 离 Mermaid 决策登记：需 duration/anchors/nested boxes 级时序；按 11.3 第 2、7 行切 PlantUML Sequence (Teoz)

关键标注要素：故障生命周期

```plantuml
@startuml
!pragma teoz true
title 图 G-C-08｜故障模式与生命周期托管（时序+持续期，Teoz）
participant "客户端" as C
participant "内核通道" as K
participant "服务管理器" as M
participant "服务端" as S
C -> K: 建立连接 {start} setup
K -> S: 权限检查点/端点交付
C -> K: 发送消息（拷贝次数 2 次）
K -> S: 唤醒并有界排队
S -> K: 回复
K --> C: 完成/错误
... 对端崩溃或僵死 ...
S -> M: 崩溃上报 {end}
M -> S: 按策略重启（launchd/systemd/SCM）
K --> C: 连接失效：SIGPIPE/EPIPE、XPC invalidation、ERROR_BROKEN_PIPE
C -> K: 重建连接（生命周期：引用计数归零后回收）
note over C, S
  范式：结构化；内核对象=连接/队列/句柄
  阻塞/唤醒点=等待回复与重启唤醒
end note
@enduml
```

#### G-C-09｜乙型舍弃时间线｜语法 `mermaid`｜范式 `结构化`

关键标注要素：舍弃时间线

```mermaid
timeline
    title 图 G-C-09｜乙型舍弃/受限时间线（6 条全局清单）
    "Windows 8" : D-W-03 AppContainer 独立对象命名空间与回环约束
    "macOS 10.7→" : D-M-01 DO/NSConnection/NSMachBootstrapServer 弃用，推荐 XPC
    "macOS 12.0 (Monterey)" : D-M-02 C 侧代码签名要求 API 引入
    "2023-03 (Build 25314)" : D-W-01 Remote Mailslots 默认禁用（错误 3025）
    "Windows Server 2025" : D-W-01 官方措辞「已弃用」，未来可能移除
    "macOS 13.0/14.4/26.0" : D-M-02 分级时间线（ObjC / 轻量 / requirement 对象）
    "Linux 持续" : D-L-01 SysV IPC 受 IPC namespace 隔离；io_uring 受 seccomp 默认禁用（受限而非移除）
    "Windows 现行文档" : D-W-02 注册表不建议用于新的 IPC 协议
```

#### G-C-10｜收敛趋势（fd 化/能力化/结构化消息/特权隔离/异步环）｜语法 `mermaid`｜范式 `结构化`

关键标注要素：收敛趋势

```mermaid
flowchart LR
  subgraph T["收敛趋势（5 要素：内核对象/拷贝/阻塞唤醒/权限检查/生命周期）"]
    A["fd 化 / handle 化"] --> B["能力化"]
    B --> C["结构化消息"]
    C --> D["特权隔离助手进程"]
    D --> E["异步环：io_uring / IOCP / kqueue"]
  end
  A1["memfd/pidfd/io_uring"] --> A
  B1["Mach port right / SCM_RIGHTS"] --> B
  C1["MIG/XPC/MIDL/D-Bus/SQE"] --> C
  D1["XPC+LaunchDaemon / COM+ALPC / D-Bus+polkit"] --> D
  E1["提交-完成解耦，减少系统调用"] --> E
  NOTE["图 G-C-10｜范式：结构化；OOP 契约仅为框架层局部补充"]
```

### 机动

#### G-C-11｜机制索引图谱（机动）｜语法 `dot`｜范式 `结构化`

> 离 Mermaid 决策登记：大规模机制谱系需 cluster/rank 精确控制；按 11.3 第 5 行切 Graphviz

关键标注要素：机动/机制索引

```dot
digraph G_C_11 {
  rankdir=TB; compound=true; fontname="WenQuanYi Micro Hei";
  label="图 G-C-11｜机制索引图谱（机动）｜范式：结构化";
  subgraph cluster_w { label="Windows 档（11 机制族）"; color="#36c";
    w [shape=record,label="{剪贴板/DDE|Section|Mailslot|管道|ALPC/RPC|COM|窗口消息|Winsock|AppServices|文件/注册表|IOCP}"];
  }
  subgraph cluster_l { label="Linux 档（13 机制族）"; color="#393";
    l [shape=record,label="{pipe|signal|SysV|POSIX|AF_UNIX|AF_INET|SCM_RIGHTS|eventfd|memfd|pidfd|io_uring|D-Bus|Binder}"];
  }
  subgraph cluster_m { label="macOS 档（10 机制族）"; color="#c33";
    m [shape=record,label="{Mach port|launchd|MIG|XPC|NSXPC|CFMessagePort|DO|通知/AE/Pasteboard|BSD-POSIX|沙箱}"];
  }
  idx [shape=box,style=filled,fillcolor="#fff3cd",label="机制索引 M-<档前缀>-<序号>；图编号 G-<档前缀>-<层号>-<序号>"];
  w -> idx; l -> idx; m -> idx;
}
```

#### G-C-12｜跨系统舍弃模式对照（机动，框架层对象关系）｜语法 `plantuml`｜范式 `结构化+OOP`

> 离 Mermaid 决策登记：框架层官方明示对象模型/IDL 需 UML 语义；按 11.3 第 3 行切 PlantUML Class/Object

关键标注要素：机动/舍弃模式

```plantuml
@startuml
title 图 G-C-12｜跨系统舍弃模式对照（机动）｜范式：结构化+OOP
class "遗留/受限形态" as Legacy
class "Windows: DDE/NetDDE, Mailslot, 注册表 IPC" as W
class "macOS: Distributed Objects, NSConnection" as M
class "Linux: SysV IPC 裸用, 抽象 socket 无权限" as L
class "现代替代" as Modern
class "XPC / NSXPCConnection (协议与代理)" as XPC
class "命名管道 / COM / RPC (接口契约)" as COM
class "AF_UNIX / D-Bus / polkit (总线与策略)" as DBUS
Legacy <|-- W
Legacy <|-- M
Legacy <|-- L
Modern <|-- XPC
Modern <|-- COM
Modern <|-- DBUS
W ..> COM : 迁移
M ..> XPC : 迁移
L ..> DBUS : 迁移
note bottom
  5 要素：内核对象=连接/端口/句柄；拷贝次数=2 次或共享映射
  阻塞/唤醒点=连接失效与等待回复；权限检查点=建立/入队
  生命周期=服务管理器托管；OOP 术语仅用于官方明示对象模型
end note
@enduml
```

### 导航图

#### G-C-NAV-01｜三大系统 IPC 全局总览｜语法 `mermaid`｜范式 `结构化`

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
  NOTE["图 G-C-NAV-01｜三大系统 IPC 全局总览｜范式：结构化｜5 要素：内核对象/拷贝次数/阻塞唤醒点/权限检查点/生命周期"]
```

## 本档图预算表（逐行登记节选）

| 图编号 | 层/类别 | 机制族/内容 | 语法 | 切换理由 | 范式 | 关键标注要素 |
|---|---|---|---|---|---|---|
| G-C-01 | 比较/策略/演进 | 分层总览（L0~L3 同层对照） | mermaid | — | 结构化 | 分层总览/对照 |
| G-C-02 | 比较/策略/演进 | 选择决策树 | mermaid | — | 结构化 | 决策树/选择策略 |
| G-C-03 | 比较/策略/演进 | 性能 × 维护成本象限矩阵 | mermaid | — | 结构化 | 象限矩阵/1-5 分 |
| G-C-04 | 比较/策略/演进 | Windows 版本 timeline | mermaid | — | 结构化 | 版本 timeline |
| G-C-05 | 比较/策略/演进 | Linux 内核版本 timeline | mermaid | — | 结构化 | 版本 timeline |
| G-C-06 | 比较/策略/演进 | macOS 版本 timeline | mermaid | — | 结构化 | 版本 timeline |
| G-C-07 | 比较/策略/演进 | 架构差异对照 | dot | 架构差异与命名空间包含关系需 cluster/rank；按 11.3 第 5 行切 Graphviz | 结构化 | 架构差异/命名空间 |
| G-C-08 | 比较/策略/演进 | 故障模式与生命周期托管（时序+持续期） | plantuml | 需 duration/anchors/nested boxes 级时序；按 11.3 第 2、7 行切 PlantUML Sequence (Teoz) | 结构化 | 故障生命周期 |
| G-C-09 | 比较/策略/演进 | 乙型舍弃时间线 | mermaid | — | 结构化 | 舍弃时间线 |
| G-C-10 | 比较/策略/演进 | 收敛趋势（fd 化/能力化/结构化消息/特权隔离/异步环） | mermaid | — | 结构化 | 收敛趋势 |
| G-C-11 | 机动 | 机制索引图谱（机动） | dot | 大规模机制谱系需 cluster/rank 精确控制；按 11.3 第 5 行切 Graphviz | 结构化 | 机动/机制索引 |
| G-C-12 | 机动 | 跨系统舍弃模式对照（机动，框架层对象关系） | plantuml | 框架层官方明示对象模型/IDL 需 UML 语义；按 11.3 第 3 行切 PlantUML Class/Object | 结构化+OOP | 机动/舍弃模式 |
| G-C-NAV-01 | 导航图 | 三大系统 IPC 全局总览 | mermaid | — | 结构化 | 导航：分层模型 5 要素标注位置 |

---

## 机制索引（按系统 / 按层 / 按图编号）

| 机制条目编号 | 机制族 | 档 | L1 Mermaid 主图 | 相关 L2/L3 图 |
|---|---|---|---|---|
| M-W-01 | 剪贴板 / WM_COPYDATA / DDE | Windows | G-W-L1-01 | 见本档图组 |
| M-W-02 | 文件映射 Section | Windows | G-W-L1-02 | G-W-L3-03 |
| M-W-03 | Mailslots / Remote Mailslots | Windows | G-W-L1-03 | G-W-L2-01 |
| M-W-04 | 匿名 / 命名管道 | Windows | G-W-L1-04 | 见本档图组 |
| M-W-05 | MSRPC / LRPC / LPC / ALPC | Windows | G-W-L1-05 | 见本档图组 |
| M-W-06 | COM / DCOM / 进程外 COM | Windows | G-W-L1-06 | 见本档图组 |
| M-W-07 | 窗口消息与会话隔离 | Windows | G-W-L1-07 | 见本档图组 |
| M-W-08 | Winsock / AF_UNIX / 回环 | Windows | G-W-L1-08 | 见本档图组 |
| M-W-09 | App Services / AppContainer | Windows | G-W-L1-09 | 见本档图组 |
| M-W-10 | 文件系统 / 注册表交换 | Windows | G-W-L1-10 | 见本档图组 |
| M-W-11 | IOCP 完成通知 | Windows | G-W-L1-11 | 见本档图组 |
| M-L-01 | pipe / FIFO | Linux | G-L-L1-01 | G-L-L3-02 |
| M-L-02 | signal / signalfd | Linux | G-L-L1-02 | G-L-L2-05 |
| M-L-03 | System V IPC 三件套 | Linux | G-L-L1-03 | G-L-L2-01 |
| M-L-04 | POSIX IPC 三件套 | Linux | G-L-L1-04 | G-L-L2-02、G-L-L3-04 |
| M-L-05 | AF_UNIX 本机套接字 | Linux | G-L-L1-05 | 见本档图组 |
| M-L-06 | AF_INET / TCP / UDP | Linux | G-L-L1-06 | 见本档图组 |
| M-L-07 | SCM_RIGHTS / 对端凭据 | Linux | G-L-L1-07 | 见本档图组 |
| M-L-08 | eventfd / timerfd | Linux | G-L-L1-08 | G-L-L2-05 |
| M-L-09 | memfd | Linux | G-L-L1-09 | 见本档图组 |
| M-L-10 | pidfd | Linux | G-L-L1-10 | 见本档图组 |
| M-L-11 | io_uring | Linux | G-L-L1-11 | G-L-L2-03、G-L-L3-05 |
| M-L-12 | D-Bus | Linux | G-L-L1-12 | G-L-L2-04 |
| M-L-13 | Binder | Linux | G-L-L1-13 | G-L-L2-06 |
| M-M-01 | Mach port / rights / mach_msg | macOS | G-M-L1-01 | G-M-L2-01、G-M-L3-01、G-M-L3-02 |
| M-M-02 | bootstrap / launchd | macOS | G-M-L1-02 | G-M-L3-03 |
| M-M-03 | MIG | macOS | G-M-L1-03 | 见本档图组 |
| M-M-04 | XPC（C API） | macOS | G-M-L1-04 | 见本档图组 |
| M-M-05 | NSXPCConnection | macOS | G-M-L1-05 | 见本档图组 |
| M-M-06 | CFMessagePort / NSMachPort / NSPort | macOS | G-M-L1-06 | G-M-L2-03 |
| M-M-07 | Distributed Objects / NSConnection | macOS | G-M-L1-07 | 见本档图组 |
| M-M-08 | 分布式通知 / Apple Events / Pasteboard | macOS | G-M-L1-08 | 见本档图组 |
| M-M-09 | BSD-POSIX 继承栈 / kqueue | macOS | G-M-L1-09 | 见本档图组 |
| M-M-10 | App Sandbox / mach-lookup | macOS | G-M-L1-10 | 见本档图组 |

---

## 验收执行结果（对照大纲 13.2）

| 验收项 | 结果 | 依据 |
|---|---|---|
| 三大系统机制无遗漏且分层标注 | ✅ | 三份系统档谱系总表（文档化/内部/遗留/受限 + 范式列） |
| 图预算 75 张与必做 11 项队列图齐备 | ✅ | 实际 75 张；L2 消息队列图 11 张与原 11 项清单一致 |
| 按文件分配 18/26/18/13 与总量一致 | ✅ | 18/26/18/13 = 75 |
| 按层/类别 34/11/14/4/10/2 与总量一致 | ✅ | 34/11/14/4/10/2 = 75 |
| 优缺点/适用场景/实现复杂度/维护成本 + 12 主维 + 6 扩展维 | ✅ | 本报告 §12 主维大表、§扩展维专项、§选择策略矩阵 |
| 选择策略矩阵含 3 项强制扩展维打分、1–5 分口径与主观性声明 | ✅ | §选择策略矩阵（性能×维护成本象限、分组权重、主观性声明） |
| 共同点/差异性/成因三段完整，差异性按 L0~L3 同层对照 | ✅ | §原理比较分析 |
| 甲乙两类舍去处理符合口径；乙型 6 条均给舍弃理由；甲型三句话制不绘图 | ✅ | 三份系统档乙型事件；对比报告 §跨系统舍弃模式对照 |
| 版本轴与发行版矩阵均有时间基准、逐格锚点与证据分级 | ✅ | 三档版本矩阵；数据截至 2026-12-22 |
| 每机制族至少 1 张 Mermaid 主图 | ✅ | L1 主流程图 34 张全部为 Mermaid |
| 所有离候选决策已登记 | ✅ | 22 张非 Mermaid 图在图预算表均填切换理由 |
| 范式标注齐全、L3 无 OOP 化叙述 | ✅ | 图预算表范式列；L3 全为 `结构化` |
| 图预算表语法/切换理由/范式三列完整 | ✅ | `raw/2026-12-22_图库与逐行登记_自检_01.md` 与各档图预算表 |
| URL 清单核验状态齐全、术语表排序与 4 列齐全 | ✅ | 本报告 §官方参考资源 URL 全表；`IPC术语中英文对照表.md` 138 条复算通过 |
| 四份报告 + 术语表口径/术语/锚点一致；raw 未被正式报告引用 | ✅ | 头部元信息块与口径摘要；正式结论均指向本表锚点 |
| 全文无代码、纯原理 | ✅ | 仅含 mermaid/plantuml/dot 图表源码代码块 |

**语法分布实测**：Mermaid 53 / PlantUML 2 / Graphviz 20（含机动 2 张）；与大纲 11.2 预估不符处已在 §0 偏差登记 A-14 修正说明。

---

## 已知局限、待验证项与后续迭代位（统一汇总，各档不散落）

| 项 | 状态 | 说明 |
|---|---|---|
| 大纲 12.2「待核验」URL 的逐条 HTTP 状态与内容哈希 | 待验证/未确认 | 正式调研阶段已核验主要锚点，但全表逐条状态记录未作为结论依据写入 |
| macOS 26/27 三个 peer_requirement API 的官方 Availability 页 | 待验证（发布物推定） | 部分页面抓取失败，版本以 Apple Developer 页面与 Xcode 26 SDK 头文件为准 |
| pidfd 6.5「增强」 | 待验证/未确认 | 未找到 S/A 级官方依据，已从版本轴删除（偏差登记 A-5） |
| 截至 2026-12-22 最新稳定内核小版本号、io_uring 各 opcode 完整版本表 | 待验证/未确认 | 版本轴以「特性进入主线」为准，发行版可用另列 |
| 银河麒麟各版本内核 config、D-Bus 实现与 LSM 默认策略 | 待验证/未确认 | 无 S/A 级官方矩阵，不采信未验证第三方结论 |
| CentOS Stream 与 RHEL minor release 特性回移对照 | 待验证/未确认 | 发行版矩阵按代表样本标注 |
| 第三方实测性能数据 | 排除出结论 | 仅列入待验证项池，不进打分与矩阵 |
| 26H2 之后 Windows 版本节奏、AF_UNIX 未来 SOCK_DGRAM 支持、Remote Mailslots 具体移除版本 | 待验证/未确认 | 无官方承诺 |
| 图形语法三套工具链的 SVG/PNG 渲染产物 | 中间产物 | 存于 `raw/` 图渲染自检，不纳入正式报告体系 |

后续迭代位：矩阵逐格锚点补全、机制索引扩为全量机制条目、执行结果记录随版本快照滚动更新。

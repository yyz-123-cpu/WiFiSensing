# 项目进展

## 2026-06-06

- 接手项目负责人角色。
- 读取并启用 brainstorming、planning-with-files、computer-use、documents 工作流。
- 建立长期项目计划、调研记录和进展日志。
- 确认 VS Code ESP-IDF 扩展、ESP-IDF v5.1.2 路径和工具目录。
- 尝试使用 Computer Use 查看 VS Code；Windows 辅助连接当前不可用，重试后仍失败。
- 成功提取并审阅 `嵌赛.doc` 全文，确认其为 Wi-Fi 感知方案评估而非官方赛题规则。
- 查到 2026 应用赛道关键时间和指定平台约束。
- 发现 VS Code 配置为 IDF v5.5.1，而系统环境变量为 v5.1.2，且 v5.1.2 Python 依赖冲突。
- 验证 IDF v5.5.1 可通过现有 Python 3.11 环境运行。
- 完成首轮开源项目筛选，确定官方 `esp-csi` 为主基线，排除 PC 推理依赖和 DensePose 类高风险路线。
- 用户确认已报名乐鑫 ESP32-S3 Wi-Fi 感知方向，平台约束已解除。
- 用户确认优先实现智慧养老安全监测与多节点区域定位/轨迹。
- 用户确认桌面微缩与真实房间两者都做，先实现桌面微缩场景。
- 用户确认先用手部扰动调试，最终使用小车搭载含水模型。
- 用户确认采用 1 个发射/协调节点 + 3 个区域 CSI 接收节点的推荐架构。
- 用户要求基于已有项目进一步细化算法框架，设计确认暂缓。
- 已确认多个候选仓库可访问，开始实现级代码调研。
- 已获取官方 `esp-csi` 与 ESPectre 本地源码；批量获取第三个仓库时网络中断，后续改为逐仓库调研。
- 网络恢复后继续重试，成功获取 `ESP32-CSI-Tool` 和 `WiFi-CSI-Sensing-Benchmark`；大型数据集仓库仍在对象下载阶段中断，改用稀疏检出。
- 网络恢复后已完成全部关键仓库的稀疏获取和实现级调研，包括 `esp-csi`、ESPectre、ESP-Fi-HAR、ESP32-CSI-Tool、ESP32-WiFi-Sensing、ESP32-Realtime-System、SenseFi、RuView 和 APL。
- 确认算法主路线为接收端轻量特征提取、协调端特征级多节点融合，以及“冲击后静止”多阶段疑似跌倒状态机。
- 完成采样率、校准流程、子载波选择、滤波、滑窗、特征包、区域定位、事件状态机和对照实验的细化设计，等待用户确认。
- 用户正式确认采用细化后的算法框架；开始收敛第一阶段验收指标、系统边界和演示流程。
- 用户确认第一阶段验收指标、现场演示流程和明确不做的范围。
- 编写正式设计规格 `docs/superpowers/specs/2026-06-06-wifi-sensing-safety-system-design.md`。
- 完成规格自审：明确 ESP-NOW/SoftAP 同信道通信、报警从冲击时刻计时、正式测试最小样本数和指标统计口径。
- 用户审阅并确认正式设计规格，项目进入实施规划。
- 将实现拆为三个连续阶段；完成第一阶段详细实施计划，覆盖工程基线、主机端 TDD、单链路 CSI、特征协议、串口采集和双板验收。
- 完成第一阶段实施计划自审：共 10 个任务、50 个测试优先步骤；拆分主机可测队列与 ESP-IDF CSI 适配器，并固定双角色独立构建流程。
- 用户选择子代理驱动执行，并要求主动控制上下文规模。
- 调研公开 agent skills，决定采用 `obra/superpowers` 的逐任务双审查流程；ESP32 专项 skill 仅作参考，不引入不适用或许可不清的技能。
- 创建开发分支 `codex/phase-1-single-link-csi`，开始执行第一阶段任务。
- Task 1 主机 CTest 已通过；发现 ESP-IDF v5.5.1 Windows Kconfig 对中文工作区路径转码失败，改用指向同一仓库的临时 ASCII 路径映射完成后续构建。
- Task 1 完成：建立 ESP-IDF/ESP32-S3 固件和主机 CTest 脚手架；真实经历 RED/GREEN，IDF v5.5.1 构建成功；规格审查与代码质量审查通过。提交 `c2187ef`。
- Task 2 实现完成并提交 `152c753`：新增 CSI 帧类型、输入质量门控、I/Q 幅值转换及完整边界测试；host CTest 与 ESP-IDF 增量构建通过。
- 纯只读审查代理多次出现调度空转；后续由下一任务的独立实现代理先完成上一任务的规格与质量审查，审查通过后才允许继续实现。
- Task 2 独立审查发现范围内奇数长度和 `int8_t` 极值幅值测试缺口；通过隔离 worktree 做变异测试并修复，提交 `0e4d42c`，最终规格与质量审查通过。
- Task 3 完成并提交 `1a4b0ef`：实现 Welford 样本方差和固定窗口 Hampel 中心过滤；主机测试通过。原实现代理中断，无法确认真实 RED 记录，已如实标记。
- 建立真实纯 ASCII detached worktree `C:\codex-wifi-idf-build`，解决 ESP-IDF 中文路径问题；Task 3 在 ESP-IDF v5.5.1 下完整构建成功，固件约 `0x32ed0` 字节。
- Task 3 经 Task 4 独立代理确认规格与质量通过。
- Task 4 完成并提交 `c84f0d8`：实现空场校准、稳定子载波 CV 排名、间距约束、基线输出和失败清零；真实 RED/GREEN，host CTest 与 ESP-IDF v5.5.1 增量构建通过。
- Task 4 经 Task 5 独立代理确认规格与质量通过。
- Task 5 完成并提交 `f6fdff8`：实现有界内存单链路流水线，输出质量、运动、存在、冲击、基线距离和相位加速度特征；真实 RED/GREEN、严格警告编译、host CTest 与 ESP-IDF v5.5.1 增量构建通过。
- Task 5 独立审查发现校准索引越界、冲击峰值未在快速窗口保留、空间变异系数缺失；分别通过 TDD 修复并提交 `c914989` 与 `e3b0115`。最终 Task 5 规格与质量双审查通过，host CTest、严格警告构建和 ESP-IDF v5.5.1 构建通过。
- Task 6 完成并提交 `dde5f94`：实现 30 字节小端版本化特征包、Q15/Q8.8 饱和量化、CRC-16/CCITT-FALSE、错误门禁和非有限浮点防护；Task 5 双审查通过，host CTest 普通与严格构建均 2/2 通过。
- Task 6 经 ESP-IDF 强制重新配置验证，`feature_protocol.c` 已真实编译为组件库；固件仍为 `0x32ed0` 字节，应用分区剩余 80%。
- Task 7 完成并提交 `6973a06`：实现固定容量 4 的 lock-free SPSC CSI 队列、drop-oldest 溢出语义和 ESP-IDF v5.5.1 CSI 回调适配器。接管审查通过 RED 测试发现并修复 consumer 在 producer 并发覆盖最旧槽时永久自旋的问题；host CTest 普通/严格构建均 3/3 通过。
- Task 7 经 ESP-IDF 强制重新配置验证，`csi_frame_queue.c` 与 `csi_receiver_idf.c` 已真实编译；固件仍为 `0x32ed0` 字节，应用分区剩余 80%。

## 2026-06-12

- Task 8 完成并提交 `130a05a`：实现单链路 ESP-NOW coordinator/receiver 双角色运行时、CSI 接收、30 秒校准门禁、健康与特征输出。
- Task 8 独立审查与控制端复核通过；修复了 CSI 前置混杂模式、HT20/MCS0 固定速率、角色配置隔离、实际 PPS/loss、无帧校准重试及有界队列 drain 等问题。
- Task 9 完成并提交 `7aac5a8`：新增 921600 baud 串口采集工具、结构化 JSONL、原始字节证据、每秒计数、严格记录解析、排他输出路径和完整双板 bring-up 清单。
- Task 9 独立审查发现并修复预期复位锚点、最终协调器断电的串口中断闭环，以及 pyserial 默认 DTR/RTS 可能触发自动复位的问题；最终复审无 blocking/important 问题。
- Python 串口工具测试 20/20 通过；主机 CTest 普通与严格警告构建均 3/3 通过。
- ESP-IDF v5.5.1 角色隔离完整构建通过：coordinator `0xbba50`，receiver `0xbdd90`；生成配置分别仅含 `CONFIG_SENSING_ROLE_COORDINATOR` 与 `CONFIG_SENSING_ROLE_RECEIVER`。
- 构建镜像 SHA-256：coordinator `E4B863C4CBE320EC5D799F60223E734675AB47428E94C4AB50D290661342D9FE`；receiver `A71DB322E1286F5642DD5446B831B67F51C05E3AEDA46EE6F2A1EC7644752AF6`。
- ASCII detached worktree `C:\codex-wifi-idf-build` 已对齐 `7aac5a8` 且保持干净。
- 当前电脑没有检测到串口设备；下一步为 Task 10 双板刷写、校准、五分钟链路验收和桌面场景采集。

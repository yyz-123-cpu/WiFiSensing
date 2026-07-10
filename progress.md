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
- Task 10 双板实测推进：COM3 确认为 coordinator，COM4 确认为 receiver，两块板均使用板载 PCB 天线。
- 通过真实采集迭代单链路算法：拆分 CSI producer/consumer、吸收突发调度、移除未校正相位对冲击分数的影响，并从空间 CSI 残差派生动态特征。
- 新增静态占用检测：以校准 RSSI 为基线，使用绝对偏移、滞回、连续确认和慢空场参考跟踪；最终提交 `7ed448e` 将连续确认缩短至 300 ms，并把候选最大帧间隔收紧至 100 ms。
- `7ed448e` 主机 CTest 普通/严格构建均 3/3 通过，Python 测试 21/21 通过；独立复查无 blocking findings。
- 最终 3 轮提示占用复验通过：3/3 放入与 3/3 移出均识别，所有稳定区间准确率 100%，溢出 0。
- 完成标定后 360.99 秒双板链路验收：coordinator 100 PPS 且发送失败 0；receiver 平均 92.35 PPS、质量均值 0.997、丢包均值 0.0765、溢出 0、异常复位/崩溃 0、特征输出 10 Hz。
- 五分钟单链路验收结论为 PASS，详细记录见 `docs/bringup/phase-1-7ed448e-acceptance-report.md`。
- Phase 1 尚未整体完成：仍需记录重复冲击检查和 coordinator 断电后的 receiver 无陈旧特征检查。
- 完成 20 次提示轻敲检查：轻敲 impact 峰值 `0.21-0.34`，空场最大值 `0.33`，无法区分，结论 FAIL；证明空间残差特征会抑制公共桌面振动。
- 完成 20 次水瓶扶正/侧倒检查：侧倒峰值 `0.28-0.65`，扶正峰值 `0.27-1.00`；阈值 0.4 虽检出侧倒 17/20，但扶正误触发 16/20，结论 FAIL。
- 明确不通过降低阈值伪造冲击指标；疑似跌倒保留为多节点一致性 + 冲击后静止状态机 + 机械化动作夹具的下一阶段任务。
- 完成 coordinator 断电失效检查：COM3 断开后约 1 秒，COM4 报告 CSI 0、loss 1.0、quality 0.0；持续 24 秒无陈旧 FEATURE、无溢出、无崩溃，结论 PASS。
- Phase 1 单链路工程基础完成：传输、校准、占用、健康、五分钟稳定性和断电失效处理均通过；但正式 Phase 1 验收因重复冲击不可区分而为 FAIL，完成门槛保持开放。
- 开始多接收节点融合的前置工作以解决冲击门槛；解决后必须重新执行 Phase 1 正式完成门槛。
# 2026-06-12 Phase 2A Checkpoint

- Added coordinator ESP-NOW feature ingress, static MAC/node binding, 100 ms
  three-node fusion, freshness/degraded handling, and impact-then-stillness
  state machine in commits `e2c5c6b` and `79678c7`.
- Host CTest ordinary and strict builds pass 6/6; Python tests pass 23/23.
- ESP-IDF v5.5.1 builds pass for coordinator and receiver node IDs 1, 2, and
  3. Generated role and node-ID configurations were verified.
- Current coordinator binds receiver node 1 MAC `e0:72:a1:f3:bb:f4`; receiver
  node 2 and 3 MACs remain unconfigured until those boards are identified.
- Next physical gate: flash COM3 and COM4 for the two-board feature-uplink
  proof, then identify and bind the remaining receiver boards.

## 2026-06-15 Phase 2B Dashboard

- Completed the computer/Raspberry Pi upper-computer dashboard with serial
  reconnect, recording, replay, WebSocket snapshots, event evidence, traces,
  and an approved low-saturation scientific-instrument UI.
- Historical replay acceptance passes: upright stable, hand wave returns
  stable, and bottle fall reports local persistent change at node 2.
- Added backward-compatible per-node telemetry to coordinator `FUSION` output
  so the live dashboard can render a truthful qualitative spatial response.
- Hardened the dashboard for live demonstration: silent streams become stale,
  slow browsers cannot block serial ingestion, old verdicts clear on
  authoritative reset/recovery signals, and live recording preserves a raw
  serial companion file.
- Python tests pass 81/81; host CTest passes 9/9; ESP-IDF coordinator build
  passes. No board has been flashed with the Phase 2B image yet.
- Evidence: `docs/bringup/phase-2b-dashboard-demo-report.md`.

## 2026-07-10 Algorithm Review and Recovery Plan

- Audited sensing features, fusion, event state machines, local scene change,
  edge-dataset tooling, dashboard semantics, tests, and final-field evidence.
- Confirmed that `D:\WiFi感知` GitHub main and the dirty final-field repository
  `D:\WiFiSensing` contain divergent implementations.
- Confirmed the current repository has an offline centroid baseline but no
  board-invoked `.espdl` model; the independent holdout baseline is 56%.
- Created the persistent five-phase hardening plan and marked Phase 0 source
  reconciliation as the only active phase.
- Created a source-only final-field backup at
  `D:\WiFiSensing-backup\final-field-source-20260710.zip` and verified its
  SHA-256 as `9D9D3673F5784C7A00070C2446BBC73EBE5AF4CD47D28A2720B21CF69334C25E`.
- Completed the file-level reconciliation inventory and divided the remaining
  differences into radio/configuration, CSI features, scene memory/events,
  dashboard, and evidence batches.
- Reconciled the final-field radio configuration, three-frame residual median,
  quiet RSSI/residual rebasing, signed scene changes, impact context, scene
  memory, final topology, and truthful edge-AI documentation.
- Phase 0 verification passed: Python `116/116`; normal host CTest `10/10`;
  strict host CTest `10/10`; JavaScript syntax check passed.
- ESP-IDF 5.5.1 builds passed for coordinator (`0xbf7f0` bytes) and receiver 1
  (`0xbe860` bytes); receiver overlay parity is covered by tests.
- Committed the reconciliation as `d545dcc` and pushed
  `origin/codex/algorithm-hardening`.

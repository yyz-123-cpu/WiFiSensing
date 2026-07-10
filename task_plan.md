# 2026 嵌入式芯片与系统设计大赛项目计划

## 目标

基于现有 4 块 ESP32-S3-N16R8 和 ESP-IDF，选择并完成一个有竞赛竞争力、可稳定演示、可量化评测的 Wi-Fi 感知项目。

## 当前阶段

阶段 3/4：Phase 1 正式门槛因冲击指标保持开放；并行启动多接收节点融合前置工作解决该门槛

## 阶段

1. [完成] 读取赛题文档，盘点仓库、ESP-IDF 与本机开发环境
2. [完成] 调研赛事规则、ESP32-S3 能力边界与开源项目
3. [完成] 深入拆解已有项目的算法实现与资源边界
4. [完成] 确认算法框架、验收指标、演示流程和系统边界
5. [完成] 正式设计规格已编写、自审并通过用户审阅
6. [完成] 编写第一阶段详细实施计划；后续阶段在前一阶段实测后细化
7. [进行中] 执行第一阶段：单链路工程基础完成，正式冲击指标待多节点方案解决后复验
8. [进行中] 执行第二阶段：三接收节点融合、区域定位与轨迹
9. [待开始] 执行第三阶段：疑似跌倒、Web、自动评测与演示固化

## 决策原则

- 首要目标是稳定、可重复、现场容易解释的演示效果。
- 项目必须有明确指标和对照实验，不能只展示“能跑”。
- 优先复用可靠开源基线，但形成自己的系统创新和工程闭环。
- 在方案获得用户确认前，不开始代码实现或项目脚手架。
- 已确认作品主线为智慧养老安全监测，创新点为多节点区域定位与轨迹。
- 已确认双场景策略：先桌面微缩场景，后真实单房间。
- 已确认四节点拓扑：1 个发射/协调节点 + 3 个区域 CSI 接收节点。
- 第一阶段采用子代理驱动：每个任务依次经过实现、自审、规格审查和代码质量审查。
- 子代理不继承主线程完整历史，只接收当前任务、接口和必要背景。
- 主线程持续更新 `docs/handoffs/current-context.md`；上下文较长时优先依赖磁盘检查点继续工作。

## 已知约束

- 硬件：4 × ESP32-S3-N16R8；天线可另购。
- 软件：VS Code 中已有 ESP-IDF 框架。
- 工作目录：`D:\WiFi感知`
- 输入文档：`D:\桌面\嵌赛.doc`
- 已完成报名，指定平台和赛题方向均为乐鑫 ESP32-S3 Wi-Fi 感知。

## 错误记录

| 错误 | 尝试 | 处理 |
|---|---:|---|
| PowerShell 首次并行读取全部超时 | 1 | 改用非登录 PowerShell 后成功 |
| Computer Use 原生连接不可用 | 2 | 已按插件流程重试；改用只读命令盘点环境 |
| 当前 PowerShell 的 `Format-Hex` 不支持 `-Count` | 1 | 后续改用兼容的字节读取方式 |
| 直接调用 `idf.py` 失败/依赖冲突 | 1 | 发现 VS Code 与环境变量指向不同 IDF；后续使用各版本官方 `export.ps1` 验证 |
| IDF v5.5.1 `export.ps1` 期望的 Python 3.13 环境缺失 | 1 | 显式使用已安装的 `idf5.5_py3.11_env` 后验证 `idf.py` 可运行 |
| GitHub REST API 匿名额度耗尽 | 1 | 停止重复调用，改用 GitHub 页面、原始文件和 `git ls-remote` 调研 |
| 批量浅克隆在 `ESP-Fi-HAR` 检出时网络中断 | 2 | 用户确认临时断网；重试仍在大型数据集对象处中断，改用稀疏检出只取算法代码 |
| 首次并行派发 skill 审计代理时同时指定 `fork_context` 和 `agent_type` | 1 | 工具不允许该组合；改为无历史上下文的独立 explorer 代理 |
| ESP-IDF v5.5.1 在 Windows 中文工作区路径下生成 Kconfig 文件失败 | 2 | 工具将 `D:\WiFi感知` 错转码为不存在的路径；后续通过指向同一仓库的临时 ASCII 路径映射执行 IDF 构建 |
| 多个只读审查子代理在简单 diff 上长时间空转 | 4 | 关闭空转代理；后续向独立审查代理直接提供完整差异和固定输出格式，减少工具探索 |
| 未显式隔离 `SDKCONFIG` 的双角色构建都落到 coordinator | 1 | 清理错误构建目录；后续只使用角色独立 build 目录、build-local `sdkconfig` 和对应 defaults，并核对生成宏 |
# Phase 2A Immediate Status

- [x] Write the Phase 2A multi-node fusion implementation plan.
- [x] Implement and host-test bounded feature ingress.
- [x] Implement and host-test freshness-weighted three-node fusion.
- [x] Implement and host-test impact-then-stillness state machine.
- [x] Integrate ESP-NOW receive callback and coordinator fusion runtime.
- [x] Add unique receiver node 1/2/3 build configurations.
- [x] Add structured `FUSION` serial capture support.
- [x] Build and verify four isolated ESP-IDF images.
- [ ] Flash COM3/COM4 and prove one-node feature uplink.
- [ ] Identify and bind receiver node 2/3 factory MACs.
- [ ] Run four-board transport, degraded-mode, and event acceptance.

# 2026-07-10 Algorithm Hardening Program

- [IN PROGRESS] Phase 0: reconcile the final-field repository with GitHub main.
- [PENDING] Phase 1: robust and time-normalized CSI feature foundation.
- [PENDING] Phase 2: unified quality-aware three-link event state machine.
- [PENDING] Phase 3: real ESP-DL model training, export, and board deployment.
- [PENDING] Phase 4: long-duration validation, UI semantics, and final evidence.

Detailed plan and acceptance gates:
`docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`

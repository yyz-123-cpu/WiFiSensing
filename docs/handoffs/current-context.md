# 当前实施上下文（精简检查点）

更新日期：2026-06-12

## 当前目标

执行 `docs/superpowers/plans/2026-06-06-phase-1-single-link-csi-foundation.md`，建立可测试的单链路 CSI 基础。

## 当前状态

- 分支：`codex/phase-1-single-link-csi`
- 已确认设计：`docs/superpowers/specs/2026-06-06-wifi-sensing-safety-system-design.md`
- 当前任务：Phase 1 单链路工程基础已完成，但正式冲击门槛未通过；启动 Phase 2 多接收节点融合前置工作解决该门槛
- COM3：coordinator，PCB 天线，factory MAC `dc:b4:d9:2b:dc:28`
- COM4：receiver，PCB 天线，factory MAC `e0:72:a1:f3:bb:f4`
- ESP-IDF 可用版本：`E:\software\Espressif\frameworks\esp-idf-v5.5.1`
- Python 环境：`E:\software\Espressif\python_env\idf5.5_py3.11_env`
- 主机 C 编译器：`D:\vscode\mingw64\bin\gcc.exe`
- ESP-IDF 在中文工作区路径下会把 `D:\WiFi感知` 错转码为 `D:\WiFi鎰熺煡`；IDF 构建必须通过指向同一仓库的临时 ASCII 路径映射执行。
- 固件构建统一使用真实纯 ASCII detached worktree：`C:\codex-wifi-idf-build`。构建前将它 checkout 到待验证提交，并显式加入 Ninja、CMake、Xtensa 工具路径及 `ESP_ROM_ELF_DIR=E:\software\Espressif\tools\esp-rom-elfs\20241011`。
- ASCII worktree 当前已对齐固件提交 `7ed448e`；存在一个与本任务无关的旧未跟踪构建目录，不要删除。
- 双角色必须使用不同 build 目录和 build-local `sdkconfig`，并显式传入 `sdkconfig.coordinator` / `sdkconfig.receiver`；否则两份固件可能都落到 coordinator。
- 硬件执行清单：`docs/bringup/phase-1-hardware-checklist.md`

## 已完成提交

- `c2187ef`：Task 1 工程脚手架、主机 CTest、ESP-IDF 首次构建；双审查通过。
- `152c753` + `0e4d42c`：Task 2 CSI 帧类型、质量门控、I/Q 幅值转换和边界测试；独立审查发现的奇数长度与极值幅值测试缺口已修复，规格与质量审查通过。
- `1a4b0ef`：Task 3 Welford 在线统计与 Hampel 过滤；host CTest 与 ESP-IDF v5.5.1 完整构建通过，等待下一任务代理独立审查。
- `c84f0d8`：Task 4 空场校准与稳定子载波选择；真实 RED/GREEN、host CTest 和 ESP-IDF v5.5.1 增量构建通过，等待下一任务代理独立审查。
- `f6fdff8`：Task 5 单链路特征流水线；真实 RED/GREEN、严格警告编译、host CTest 和 ESP-IDF v5.5.1 增量构建通过，等待下一任务代理独立审查。Pipeline 结构体 872 字节、无堆分配。
- `c914989`：Task 5 审查修复，拒绝越界校准索引。
- `e3b0115`：Task 5 审查修复，快速窗口保留冲击峰值并计算每帧空间变异系数；最终 Task 5 规格与质量双审查通过。
- `dde5f94`：Task 6 版本化 30 字节特征包、定点量化和 CRC-16/CCITT-FALSE；host CTest 普通/严格构建 2/2 通过，ESP-IDF 强制重新配置后真实编译协议组件。
- `6973a06`：Task 7 固定容量 lock-free SPSC CSI 队列与 ESP-IDF CSI 回调适配器；修复并发覆盖导致 consumer 永久自旋的问题，host CTest 普通/严格构建 3/3 通过，ESP-IDF 强制重新配置后真实编译组件。
- `130a05a`：Task 8 单链路 ESP-NOW coordinator/receiver 运行时；双角色独立构建与审查通过。
- `7aac5a8`：Task 9 串口采集工具、Python 测试和可复现双板 bring-up 清单；最终独立复审无 blocking/important 问题。
- `7ed448e`：静态占用连续确认缩短至 300 ms，并将候选最大帧间隔收紧至 100 ms；边界测试与独立复查通过。
- `8217383`：新增可重复的 3 轮占用提示与动作标记脚本。

## 最新验证

- Python：21/21 通过。
- Host CTest：普通与严格警告构建均 3/3 通过。
- ESP-IDF v5.5.1 隔离构建：coordinator `0xbba50`，receiver `0xbe0f0`。
- 生成角色宏分别为 `CONFIG_SENSING_ROLE_COORDINATOR` 与 `CONFIG_SENSING_ROLE_RECEIVER`。
- coordinator SHA-256：`DB82B98BAAFDDE1C92F162DD0DD2C5184E60995B3BD9C2250D68F1683FC4B83B`
- receiver SHA-256：`8C062F0BBDB320361B4AE49F39AD8B7E808618DBE350E3885623A2D279E46AB0`
- 最终提示占用复验：3/3 放入、3/3 移出，稳定区间均为 100%，溢出 0。
- 五分钟链路验收：标定后 360.99 s；coordinator 100 PPS、receiver 92.35 PPS、质量 0.997、丢包 0.0765、溢出 0、崩溃 0、特征 10 Hz。
- 详细验收记录：`docs/bringup/phase-1-7ed448e-acceptance-report.md`
- 重复冲击负结果：轻敲与空场不可分；水瓶侧倒与扶正不可分。不要降低阈值强行通过，留待多节点状态机与机械化动作夹具。
- coordinator 断电检查通过：约 1 秒内 CSI 降为 0，loss 变为 1.0，持续 24 秒无陈旧 FEATURE、无溢出或崩溃。

## 执行规则

- 每个任务使用独立实现代理，不并行派发会写同一工作区的实现任务。
- 实现代理必须先测试失败，再最小实现，再验证并提交。
- 每个任务提交后先做规格符合性审查，再做代码质量审查；问题修复并复审后才能进入下一任务。
- `.research` 只用于调研，不纳入项目提交。
- 主线程只保留协调信息；重要决定、测试结果和阻塞写入磁盘文件。
- 审查代理若自行遍历导致空转，改为向独立代理提供完整差异与明确审查清单；不得省略审查结论。

## 下一步

基于 Phase 1 实测结果细化三接收节点融合计划。保留 `7ed448e` 作为单链路固件基线；不要降低 impact 阈值，疑似跌倒必须依赖多节点一致性、冲击后静止状态机和机械化动作夹具。解决后重新执行正式 Phase 1 完成门槛。
# Phase 2A Current Checkpoint

- Current source commit: `dec9749`
- Plan: `docs/superpowers/plans/2026-06-12-phase-2a-multi-node-fusion.md`
- Hardware checklist: `docs/bringup/phase-2a-four-board-checklist.md`
- COM3 remains coordinator; COM4 remains receiver node 1.
- COM5 is identified as receiver node 2 candidate, factory MAC
  `e0:72:a1:f4:ba:e8`.
- COM8 is identified as receiver node 3 candidate, factory MAC
  `e0:72:a1:f5:2e:bc`.
- Coordinator configuration now statically binds all three receiver factory
  MACs to node IDs 1, 2, and 3.
- Host CTest ordinary/strict: 6/6. Python: 25/25.
- ESP-IDF v5.5.1 coordinator and receiver1/2/3 isolated builds: PASS.
- Final four-board images were built in isolated `build-*-dec9749`
  directories. Their sizes and SHA-256 hashes are recorded in
  `docs/bringup/phase-2a-four-board-checklist.md`.
- Phase 2A Stage B board identification and static identity binding: PASS.
- COM3, COM5, and COM8 were flashed successfully; COM4 retained its verified
  receiver-node-1 image.
- Three-node 90-second transport smoke proof: PASS.
  - 901/901 fusion reports had `active=3`, `stale=0`, `offline=0`,
    `degraded=0`.
  - All receiver feature streams were approximately 10 Hz and receiver CSI
    minima were 87, 89, and 86 PPS.
  - All transport error and overflow counters remained zero.
  - Three unprompted impact-candidate runs occurred; two entered
    `POST_IMPACT_VERIFY`, but `FALL_SUSPECTED` remained zero.
  - Detailed evidence: `docs/bringup/phase-2a-three-node-smoke-report.md`
- Phase 2A Stage C four-board flashing and placement: PASS.
  - Desktop scene v1 is approximately 60 cm by 50 cm.
  - COM3 coordinator is top; COM8/node 3 is left; COM5/node 2 is right;
    COM4/node 1 is bottom.
  - Door/activity/bed regions are assigned to left/center/right, with nearest
    receivers node 3/node 1/node 2 respectively.
  - Frozen scene record: `docs/bringup/phase-2a-desktop-scene-v1.md`
- Phase 2A Stage A two-board feature-uplink proof: PASS.
  - 75-second passive capture produced 751 node-1 features and 751 fusion
    reports, approximately 10.0 Hz each.
  - All fusion reports had `active=1`, `offline=2`, `degraded=1`, as expected.
  - Coordinator send failures, ingress overflows, decode errors, and rejected
    features were all 0.
  - Detailed evidence: `docs/bringup/phase-2a-stage-a-uplink-report.md`
- A 390-second pre-calibration empty-scene transport capture completed:
  - All 3901 fusion reports had three active nodes with no stale, offline, or
    degraded reports; all four feature/fusion streams remained at 10 Hz.
  - No new receiver overflow occurred and coordinator transport errors
    remained zero, so transport stability passed.
  - No calibration record was captured on any port, so this is not a valid
    fresh-calibration acceptance proof.
  - The stale baseline produced severe false fall behavior: 3051/3901 fusion
    reports were `FALL_SUSPECTED`, including three runs that began during the
    capture.
  - Do not tune detector thresholds from this invalid sensing capture.
  - Detailed evidence:
    `docs/bringup/phase-2a-precalibration-empty-stability-report.md`
- Phase 2A fresh calibration and five-minute empty-scene acceptance: **PASS**.
  - COM4/node 1, COM5/node 2, and COM8/node 3 each emitted a fresh
    `CALIBRATION,status=ready` record at 96.30-97.40 CSI PPS with zero
    overflows.
  - The independent 330-second empty-scene window produced 3301 fusion
    reports and 3301 features per receiver, all at approximately 10 Hz.
  - All fusion reports had `active=3`, `stale=0`, `offline=0`, and
    `degraded=0`; receiver queue overflows remained zero.
  - No `FALL_SUSPECTED` report occurred. Three short impact-candidate runs
    occurred; only one entered `POST_IMPACT_VERIFY` and it recovered after
    approximately 0.9 seconds.
  - Detailed evidence:
    `docs/bringup/phase-2a-fresh-calibration-empty-acceptance-report.md`
- First audio-cued controlled bottle-fall diagnostic completed:
  - Cue-aligned response showed strong central-area multi-node sensitivity:
    fused impact peaked at 0.62; node impacts peaked at 0.99/0.62/0.88.
  - The capture began in `POST_IMPACT_VERIFY`, so it lacked a clean `NORMAL`
    precondition.
  - A later recurrent impact candidate matured into `FALL_SUSPECTED` 26.61
    seconds after the cue; it cannot be cleanly attributed to the cue-aligned
    push-over.
  - Multi-node sensitivity passed, but clean cue-to-fall temporal attribution
    failed. Do not tune thresholds from this single diagnostic sample.
  - Detailed evidence:
    `docs/bringup/phase-2a-controlled-bottle-fall-diagnostic.md`
- Audio-cued hand-motion negative diagnostic completed:
  - No `FALL_SUSPECTED` report occurred, so the final fall-alarm negative gate
    passed.
  - The cue-aligned hand wave still produced strong multi-node impact:
    fused impact 0.79 and node impacts 1.00/1.00/0.63.
  - It repeatedly entered `IMPACT_CANDIDATE` and `POST_IMPACT_VERIFY`, showing
    that protocol-v1 aggregate impact cannot distinguish hand motion from the
    bottle-fall diagnostic.
  - Do not tune thresholds. The next software step is a compact protocol v2
    carrying event-shape information for coordinator-side discrimination.
  - Detailed evidence:
    `docs/bringup/phase-2a-hand-motion-negative-diagnostic.md`
- No physical action is currently requested. Preserve the frozen scene and
  fresh calibration while protocol v2 is designed and implemented.

# Phase 2B Dashboard Checkpoint

- Design: `docs/superpowers/specs/2026-06-15-phase-2b-visualization-design.md`
- Plan: `docs/superpowers/plans/2026-06-15-phase-2b-upper-computer-dashboard.md`
- Demo report: `docs/bringup/phase-2b-dashboard-demo-report.md`
- Upper-computer dashboard, normalization, state reducer, serial reconnect,
  recording, replay, WebSocket service, and instrument UI are implemented.
- Python tests pass 81/81; ASCII-worktree host CTest passes 9/9.
- Historical replay acceptance passes for upright, hand wave, and bottle fall.
- Independent review fixes are included: periodic stale-aware snapshots,
  browser-isolated broadcasting, verdict reset handling, aligned spatial
  interpolation, selected-event trace markers, and raw serial evidence.
- Commit `b0b3fa8` adds backward-compatible per-node motion, presence, impact,
  and weight fields to coordinator `FUSION` output.
- ESP-IDF coordinator build passes at
  `C:\codex-wifi-build\coordinator-phase2b-b0b3fa8\wifi_sensing.bin`.
- No board has been flashed with the Phase 2B telemetry image yet.
- Next physical action must be coordinated with the operator: flash only COM3,
  then perform live static, wave, and bottle-fall dashboard acceptance.

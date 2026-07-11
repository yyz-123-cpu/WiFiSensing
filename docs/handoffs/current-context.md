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

# Phase 2B Live Object-Topple Checkpoint

- Date: 2026-06-16.
- Live service: `python -m dashboard.server --port COM3 --record captures/phase2b-borderline-topple-COM3-20260616-103229.jsonl --host 127.0.0.1 --port-http 8765`.
- Current dashboard PID after UI restart: `20048`.
- COM3 coordinator MAC verified during flash: `dc:b4:d9:2b:dc:28`.
- Latest coordinator image build path:
  `C:\codex-wifi-local-change-20260616-1027\build\coordinator\wifi_sensing.bin`.
- Latest coordinator image SHA-256:
  `5CD0E858FE9DCD522BA0A9B07E9CCDAF0E49860672A7B51BA0EF6E5C745C3207`.
- Host CTest after local-change threshold update: 9/9 passed.
- Python dashboard/capture tests after demo-phase UI update: 86/86 passed.
- JS syntax check: `node --check dashboard/static/app.js` passed.
- Browser verification: `http://127.0.0.1:8765/` shows the new
  `演示流程` / `流程说明` rows.

Live acceptance evidence in
`captures/phase2b-borderline-topple-COM3-20260616-103229.jsonl`:

- Bottle positive sample 1 passed:
  `LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE semantic=OBJECT_TOPPLE`,
  Node 2, baseline `0.20`, post average `1.00`, delta `0.80`,
  persistent ratio `1.00`, low-motion ratio `1.00`, healthy ratio `1.00`.
- Hand-wave negative sample passed after COM3 reset and upright baseline:
  dashboard returned to `环境稳定`, `engineering_verdict=NONE`,
  no new `OBJECT_TOPPLE`.
- Bottle positive sample 2 passed:
  final `LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE semantic=OBJECT_TOPPLE`,
  Node 2, baseline `0.26`, post average `1.00`, delta `0.74`,
  persistent ratio `1.00`, low-motion ratio `0.85`, healthy ratio `1.00`.
- The second positive sample intentionally demonstrates the product flow:
  earlier windows had enough persistent presence but insufficient stillness
  (`low_motion_ratio` 0.34, 0.50, 0.64), then passed at 0.85.

New report:
`docs/bringup/phase-2b-live-object-topple-demo-report.md`.

Recommended demo script: reset COM3 with the bottle upright, wait 25 seconds,
show hand-wave negative first, then bottle-topple positive. Explain the UI as
`基线稳定 -> 局部变化确认中 -> 物体倒伏已确认`.

# Phase 2B Replay Insurance Checkpoint

- Date: 2026-06-16.
- Added replay speed CLI support:
  `python -m dashboard.server --replay <clip.jsonl> --replay-speed 4`.
- Added reusable clip builder:
  `python -m tools.build_demo_replay <source.jsonl> <output.jsonl> --start-device-ms <ms> --end-device-ms <ms>`.
- Created fallback demo clip:
  `captures/demo-object-topple-20260616.jsonl`.
- Clip source:
  `captures/phase2b-borderline-topple-COM3-20260616-103229.jsonl`.
- Clip window: `200000 ms` to `276000 ms`; generated `2331` records and
  `51` events.
- Verified fallback replay server on `http://127.0.0.1:8766/` with PID `28664`.
- Final replay snapshot:
  `检测到物体倒伏`, engineering `LOCAL_PERSISTENT_CHANGE`,
  demo phase `N2 物体倒伏已确认`.
- Live serial dashboard on `http://127.0.0.1:8765/` remained untouched with PID
  `20048`.
- Tests after replay support: Python `89/89`; JS syntax check passed.
- Report:
  `docs/bringup/phase-2b-demo-replay-insurance-report.md`.

# Phase 2B Dashboard Smoothness Checkpoint

- Date: 2026-06-16.
- Root cause for occasional dashboard sluggishness: `drawScene()` recalculated
  each node's relative spatial response inside the heatmap pixel loop, causing
  repeated history slicing and median sorting during every scene draw.
- Frontend fix:
  - added `spatialResponsesByNode(nodes)` and precomputes node responses once
    per scene draw;
  - added `scheduleRender()` so WebSocket snapshots coalesce through
    `requestAnimationFrame`;
  - rate-limited heavy canvas redraws to `visualRenderIntervalMs = 500`;
  - avoids rebuilding the event list unless event signature or selected event
    changes.
- Browser verification on `http://127.0.0.1:8765/`: no console errors, source
  `serial / connected`, data valid, phase `基线稳定，等待动作`.
- Tests: Python `91/91`; `node --check dashboard/static/app.js` passed.
- Report: `docs/bringup/phase-2b-dashboard-smoothness-report.md`.

# Phase 2B Event Timing / Dashboard Reliability Checkpoint

- Date: 2026-06-16.
- Live serial dashboard restarted on `http://127.0.0.1:8765/`.
- Current dashboard PID: `3244`.
- Current live record:
  `captures/phase2b-event-timing-COM3-20260616-123858.jsonl`.
- Added event timing fields for matched event pairs:
  - `LOCAL_CHANGE_START` -> `LOCAL_CHANGE_END`
  - `EPISODE_START` -> `EPISODE_END`
  - fields: `detected_at_ms`, `confirmed_at_ms`,
    `confirmation_latency_ms`, `device_detected_ms`,
    `device_confirmed_ms`, `device_confirmation_latency_ms`
- Dashboard event list now shows absolute event time plus confirmation latency
  (for example `12:42:20.827 · 耗时 910 ms`).
- Selected evidence panel now shows first detection, confirmation time,
  host-side confirmation latency, and device-side confirmation latency.
- Added `/api/snapshot.js` script-tag snapshot fallback because the in-app
  browser can occasionally leave `fetch`/WebSocket pending while script loads
  still execute.
- The script fallback sends a lighter 80-sample history snapshot; the normal
  API/WebSocket path keeps the configured 240-sample browser snapshot.
- Replaced dashboard render scheduling with `setTimeout(..., 16)` instead of
  relying on `requestAnimationFrame`; this fixed the in-app browser case where
  script snapshots arrived but DOM rendering did not fire.
- Browser verification after reload:
  `serial · 数据有效`, `数据源：serial / connected`, data age about `31 ms`,
  phase `基线稳定，等待动作`, event log includes `耗时`.
- Tests after this checkpoint: Python `96/96`;
  `node --check dashboard/static/app.js` passed.

# Phase 3A Edge-Model Dataset Checkpoint

- Date: 2026-06-16.
- Design:
  `docs/superpowers/specs/2026-06-16-edge-model-dataset-design.md`.
- Added dataset tool:
  `tools/edge_dataset.py`.
- Added tests:
  `tests/python/test_edge_dataset.py`.
- The tool validates JSONL label segments, extracts fixed 4 s / 1 s-stride
  feature windows from `FUSION` records, and writes a stable CSV header for
  later offline training.
- Supported seed labels currently include:
  `empty`, `hand_wave`, `object_topple`, `object_upright_static`,
  `occupied_still_proxy`.
- Missing per-node telemetry from older captures is left blank in the CSV
  rather than being fabricated as zero.
- Seed label file created:
  `captures/phase3a-seed-labels-20260616.jsonl`.
- Seed feature table generated:
  `captures/phase3a-seed-features-20260616.csv`.
- Current seed distribution:
  `empty=13`, `hand_wave=8`, `object_topple=8` windows.
- Full Python regression suite after this checkpoint: `104/104` passed.
- Recommended next step: expand labeled captures using the newer normalized
  Phase 2B recordings that include per-node telemetry across all classes, then
  train a first offline baseline classifier before any ESP-DL deployment.

# Phase 3A Offline Baseline Trainer Checkpoint

- Date: 2026-06-16.
- Plan:
  `docs/superpowers/plans/2026-06-16-edge-baseline-trainer.md`.
- Added trainer:
  `tools/train_edge_baseline.py`.
- Added tests:
  `tests/python/test_edge_baseline_trainer.py`.
- The trainer reads Phase 3A feature CSV files, selects numeric feature
  columns, trains a nearest-centroid baseline, and writes a JSON summary with
  labels, feature names, confusion matrix, row-level predictions, and
  evaluation mode.
- Missing feature cells remain blank and are ignored during distance
  calculation rather than being fabricated as zero.
- Generated baseline summary:
  `captures/phase3a-seed-baseline-summary-20260616.json`.
- Current baseline result:
  `evaluation_mode=training_only`, `feature_count=99`, `train_row_count=29`,
  `eval_row_count=29`, `accuracy=1.0`.
- This `1.0` accuracy is only a training-set sanity check and must not be used
  as a competition claim because no holdout split exists yet.
- Full Python regression suite after this checkpoint: `109/109` passed.
- Recommended next step: add new labeled Phase 2B captures with explicit
  `val`/`test` splits so the trainer can produce a real holdout confusion
  matrix before any ESP-DL deployment work starts.

# Phase 3A Holdout Baseline Checkpoint

- Date: 2026-06-16.
- Holdout labels:
  `captures/phase3a-holdout-labels-20260616.jsonl`.
- Holdout features:
  `captures/phase3a-holdout-features-20260616.csv`.
- Holdout summary:
  `captures/phase3a-holdout-baseline-summary-20260616.json`.
- Report:
  `docs/bringup/phase3a-holdout-baseline-report.md`.
- Current evaluation mode: `holdout`.
- Current dataset split:
  - train windows: `29`
  - holdout windows: `25`
  - numeric features: `99`
- Current holdout accuracy: `0.56`.
- Confusion matrix:
  - `empty -> empty = 11`
  - `hand_wave -> object_topple = 7`
  - `object_topple -> hand_wave = 4`
  - `object_topple -> object_topple = 3`
- Interpretation: the baseline already separates `empty` from dynamic events,
  but it does not yet reliably separate independent `hand_wave` and
  `object_topple` captures.
- Recommended next step: collect more independent Phase 2B hand-wave and
  object-topple captures, then rerun the same holdout pipeline before trying
  stronger offline models or ESP-DL deployment.

# Phase 2B Continuous Recovery Checkpoint

- Date: 2026-06-20.
- Current hardware mapping for the live desktop scene:
  - COM4 is the current coordinator/master after the COM3/COM8 power swap.
  - COM3, COM5, and COM8 are receiver nodes.
  - The current implementation target is still the existing PCB antenna boards.
- Root cause for one-shot object-topple behavior:
  `firmware/components/local_change/local_change.c` sets `baseline_locked=true`
  after `LOCAL_PERSISTENT_CHANGE`, so future local-change detection is
  suppressed until coordinator reinit.
- Approved algorithm direction:
  `IDLE -> VERIFYING -> CONFIRMED_HOLD -> RECOVERY_DEBOUNCE -> IDLE`.
  A confirmed topple should alarm once and hold; when the same active node
  returns near its frozen baseline for a short recovery window, firmware should
  emit `LOCAL_CHANGE_END outcome=RECOVERED_OR_UNCHANGED` and re-arm.
- Design:
  `docs/superpowers/specs/2026-06-20-continuous-local-change-recovery-design.md`.
- Implementation plan:
  `docs/superpowers/plans/2026-06-20-continuous-local-change-recovery.md`.
- Room pilot deployment notes:
  `docs/deployment/pilot-room-deployment-plan.md`.
- Important storage rule from the operator: keep project documents and working
  files under `D:\WiFi感知`; avoid putting new artifacts on `C:` unless an
  ESP-IDF ASCII build path is absolutely required.

# Collaboration Rule: Reference-First Debugging

- Date: 2026-06-20.
- Operator rule: when the project hits an algorithm, stability, sensing, or
  deployment problem, do not invent an unsupported fix from scratch first.
  Re-check the previously identified strong open-source Wi-Fi sensing / ESP32
  CSI projects, inspect how they solve the same class of problem, and then
  adapt the smallest suitable pattern to this codebase.
- Working principle: "follow the staircase" - referencing proven projects may
  be slower than guessing, but it is safer and more defensible for competition
  work.
- Practical workflow for future issues:
  1. Capture local evidence from our live system.
  2. Search or reopen relevant open-source references.
  3. Compare their handling of the same issue with our current code.
  4. Propose a grounded design and only then implement with tests.

# Phase 2B Reference-Guided Re-Arm Fix

- Date: 2026-06-20.
- Live symptom: after restoring/uprighting the bottle, the dashboard still
  showed a confirmed object-topple state and firmware soon emitted another
  `LOCAL_PERSISTENT_CHANGE`.
- Local evidence from
  `captures/continuous-recovery-COM4-20260620-172439.jsonl`:
  `local_id=4` recovered on node 3, then `local_id=5` started on node 1 about
  600 ms later and confirmed with node-1 baseline `0.23`, post average `0.78`.
- Reference check:
  - Espressif `esp_wifi_sensing` uses explicit baseline reset/training and
    multi-channel FSM/debounce parameters.
  - Espressif `esp-csi` Wi-Fi sensing demo exposes UI commands for reset
    baseline and training rather than treating setup motion as a final event.
- Implemented adaptation:
  - Dashboard now exposes `LOCAL_VERIFYING` as the visible verdict when firmware
    reports `local_state=VERIFYING` or `RECOVERY_DEBOUNCE`, so an old confirmed
    object-topple no longer visually overrides a new confirmation window.
  - `local_change` now rebases all currently active low-motion node baselines at
    recovery completion before returning to `IDLE`. This prevents the restored
    static scene from immediately becoming a second false topple candidate.
- Tests added:
  - `test_new_local_verification_overrides_stale_object_topple_display`
  - `test_recovery_rebases_static_scene_before_rearming`
- Verification before firmware rebuild:
  - direct gcc host tests: all 9 targets passed.
  - Python dashboard/tools tests: 110 tests passed.
  - `node --check dashboard\static\app.js` passed.
- Firmware deployment:
  - First rebuild copied the generated `sdkconfig`, which forced UART back to
    115200 and made dashboard parsing fail because dashboard expects 921600.
  - Final flashed coordinator image was built from
    `D:\wifi_firmware_rearm921600_20260620\firmware`, excluding generated
    `sdkconfig` so `sdkconfig.defaults + sdkconfig.coordinator` applied.
  - Final image SHA256:
    `110DC602C27A958AB05B74229762ACB207DAE8B9E358B58FD7CD2B4B9F7B9CE4`.
  - `firmware\sdkconfig` was synchronized to 921600 to prevent future builds
    from silently reverting to 115200.
  - COM4 flash succeeded; post-flash dashboard source is `serial/connected`,
    active nodes `3`, stale `0`, offline `0`.

# Phase 2B Presence Full-Scale Fix

- Date: 2026-06-20.
- Live symptom: dashboard node presence history appeared capped at `0.78`
  even though traces are drawn on a fixed `0..1` scale.
- Evidence:
  - `/api/snapshot` showed 240-point node history maxima at exactly `0.780`
    for the strongest receivers.
  - `dashboard/static/app.js::drawTrace` already clamps values to `0..1` and
    does not auto-scale to the observed maximum.
  - `fusion_core` only clamps feature values to `0..1`; it does not contain a
    `0.78` cap.
- Root cause:
  `firmware/components/sensing_core/sensing_core.c` used
  `SENSING_OCCUPANCY_CONFIRMED_GAIN 0.78f`, so receiver-side confirmed static
  occupancy could not reach full-scale unless dynamic CSI residual dominated.
- Fix direction:
  keep the same enter/exit debounce and multi-node verification logic, but let
  confirmed static occupancy report full-scale confidence by changing
  `SENSING_OCCUPANCY_CONFIRMED_GAIN` to `1.0f`.
- Test coverage:
  `test_pipeline_strong_static_presence_can_reach_full_scale` guards against
  reintroducing a hidden `0.78` ceiling.
- Deployment notes:
  - The change runs on receiver firmware, not only the coordinator.
  - Initial multi-receiver flashing via `idf.py flash` reused the shared
    generated `sdkconfig` and accidentally rebuilt COM3/COM5 as `node=3`.
  - Corrected by rebuilding `build-rx1-fix` and `build-rx2-fix` from a clean
    sdkconfig, verifying `CONFIG_SENSING_NODE_ID`, and flashing the confirmed
    binaries with direct `esptool` commands.
  - Verified identities after reflashing:
    COM3 logs `HEALTH,role=receiver,node=1`, COM5 logs `node=2`, COM8 logs
    `node=3`.
  - Dashboard returned to three active receivers with quality around
    `0.90-0.94` and empty-scene presence around `0.19-0.21`.

# 2026-07-10 Authoritative Algorithm Hardening Checkpoint

- Active branch: `codex/algorithm-hardening` in `D:\WiFi感知`.
- Master execution plan:
  `docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`.
- Reconciliation inventory:
  `docs/handoffs/phase0-field-reconciliation-inventory.md`.
- `D:\WiFiSensing` is a preserved final-field evidence repository. Do not
  modify, reset, or delete it while Phase 0 reconciliation is in progress.
- Source-only backup:
  `D:\WiFiSensing-backup\final-field-source-20260710.zip`, SHA-256
  `9D9D3673F5784C7A00070C2446BBC73EBE5AF4CD47D28A2720B21CF69334C25E`.
- Final field mapping:
  - TX/coordinator: COM9
  - N1: COM6, MAC `e0:72:a1:d2:58:38`
  - N2: COM12, MAC `e0:72:a1:d3:6b:dc`
  - N3: COM13, MAC `e0:72:a1:d2:6a:ac`
- Fixed sensing channel: 1. Calibration accepts at least 50 PPS while the
  target remains 100 PPS; runtime quality still down-weights weaker links.
- Reconciled final-field behavior now includes:
  - three-frame spatial-residual median filtering;
  - quiet residual/RSSI reference adaptation and faster presence release;
  - RSSI-only confirmed occupancy gain `0.55`, intentionally superseding the
    earlier historical `1.0` full-scale experiment so an RSSI shift alone stays
    below the local-change threshold;
  - signed local scene changes and persistent scene memory;
  - three-second multi-link impact context;
  - static placement/removal separated from object-topple alarms;
  - final dashboard geometry and scene-memory display.
- Current edge-AI truth:
  - offline nearest-centroid baseline only;
  - independent holdout accuracy `0.56`;
  - no firmware-invoked `.espdl` model yet;
  - `92.43%`, `232 ms`, and `127 KB` are targets, not measured results.
- Next active work after Phase 0 closes: Phase 1 robust/time-normalized CSI
  features. Do not start free-form threshold tuning before the Phase 0 test and
  build gate is recorded.

# 2026-07-11 Phase 1A Robust Calibration Checkpoint

- Dedicated clean-task handoff:
  `docs/handoffs/2026-07-11-phase1a-hardware-phase1b-agent-handoff.md`.
- Active branch: `codex/phase1-robust-csi-features`.
- Approved design:
  `docs/superpowers/specs/2026-07-10-phase-1-robust-csi-feature-foundation-design.md`.
- Executed plan:
  `docs/superpowers/plans/2026-07-10-phase-1a-robust-calibration-and-carrier-health.md`.
- Implemented receiver-side changes:
  - log-amplitude calibration with a fixed 64-bin histogram;
  - median/MAD/IQR robust scale with a one-count quantization floor;
  - dead, saturated, and cohort-noisy carrier rejection;
  - deterministic 12-region spectral selection with spacing at least 2;
  - API version 3 and extended `CALIBRATION` diagnostics:
    `healthy`, `dead`, `saturated`, and `noisy`.
- Review finding fixed before Task 3:
  `sensing_calibrator_push()` now rejects the 65,536th frame so uint16 carrier
  counters cannot silently distort health ratios.
- Feature protocol remains version 1 and 30 bytes. Fusion/event/dashboard code
  was not changed in Phase 1A.
- Reproducible verification at commit `fb90fb4`:
  - normal Host CTest: `10/10`;
  - strict Host CTest: `10/10` with `-Wall -Wextra -Werror -pedantic`;
  - Python: `118/118`;
  - `sensing_calibrator_t`: 25,748 bytes;
  - `sensing_pipeline_t`: 1,208 bytes;
  - `sensing_calibration_t`: 124 bytes.
- ESP-IDF 5.5.1 ASCII-worktree images:
  - coordinator: 784,368 bytes,
    SHA-256 `E4257C8AAD9F5A078B422FC6F967E6232E63E2203AA7D8636A7B5060FD0AC602`;
  - receiver 1: 784,144 bytes,
    SHA-256 `5158A06D4B96124955550C271F940A32876438C77ADBDC0261B82345B231756B`;
  - receiver 2: 784,160 bytes,
    SHA-256 `96434D038B6EDCCF68DBB37598984DD41D46EA017AE680D1118A04B22F92ADD7`;
  - receiver 3: 784,160 bytes,
    SHA-256 `9F8EA9ABF387EE5FCA836B2E8160389B127CB1528958E810F527D47D0896DFDA`.
- Generated roles were inspected: coordinator has only coordinator enabled;
  receiver images have node IDs 1, 2, and 3 respectively.
- No Phase 1A image has been flashed yet. Remaining gate:
  map current COM ports by factory MAC, flash TX/N1/N2/N3, calibrate in an empty
  fixed scene, and capture at least 120 seconds. Require `healthy >= 12`, zero
  calibration overflows, no reset/crash signature, and continuous feature data.
- After the hardware smoke passes, write the Phase 1B fixed-rate timeline plan.

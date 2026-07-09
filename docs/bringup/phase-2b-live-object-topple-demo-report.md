# Phase 2B Live Object-Topple Demo Report

Date: 2026-06-16

## 现场配置

- 场景尺寸：约 60 cm x 50 cm 桌面微缩场景
- COM3：coordinator，有母板，位于上方
- COM4 / Node 1：下方
- COM5 / Node 2：右侧
- COM8 / Node 3：左侧
- 天线：ESP32-S3 板载 PCB 天线
- 演示物体：水瓶，直立作为基线，倒下作为目标状态变化
- Dashboard：`http://127.0.0.1:8765/`
- 记录文件：`captures/phase2b-borderline-topple-COM3-20260616-103229.jsonl`

本轮使用的 COM3 coordinator 固件已经加入物体倒伏语义：
`LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE semantic=OBJECT_TOPPLE`。

## 演示判据

本阶段不把 Wi-Fi CSI 可视化包装成实体成像，而是展示“相对近期稳态基线的稀疏链路响应”。评委需要看到的是一个可解释流程：

1. 水瓶直立并静置，系统建立当前链路基线。
2. 瓶子被推倒后，Node 2 的 presence 从约 `0.20-0.26` 上升到 `1.00`。
3. 系统进入“局部变化确认中”，等待约 10 秒静止证据。
4. 如果变化持续存在，且低运动比例达标，则确认“物体倒伏”。
5. 挥手只产生短时扰动，不会触发 `OBJECT_TOPPLE`。

## 正负样本结果

### 正样本 1：瓶倒确认

- 事件：`LOCAL_CHANGE_END`
- 语义：`OBJECT_TOPPLE`
- 节点：Node 2 / COM5
- local_id：`1`
- baseline_presence：`0.20`
- post_presence_avg：`1.00`
- presence_delta：`0.80`
- persistent_ratio：`1.00`
- low_motion_ratio：`1.00`
- healthy_ratio：`1.00`
- Dashboard：`检测到物体倒伏 / 物体倒伏已确认`

结果：通过。该样本说明直立基线干净时，瓶倒可以在一次 10 秒窗口内确认。

### 负样本：挥手

复位 COM3、瓶子直立、静置重建基线后，在水瓶附近挥手 3-5 秒。

- 最终页面判断：`环境稳定`
- engineering_verdict：`NONE`
- local_state：`IDLE`
- local_verdict：`NONE`
- 未产生 `OBJECT_TOPPLE`
- 未产生新的 `LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE`

结果：通过。挥手会造成短时运动/冲击扰动，但不会被确认成物体倒伏。

### 正样本 2：瓶倒复验

挥手负样本后，瓶子再次直立，确认三节点在线并重新执行瓶倒。

最终确认事件：

- 事件：`LOCAL_CHANGE_END`
- 语义：`OBJECT_TOPPLE`
- 节点：Node 2 / COM5
- local_id：`4`
- baseline_presence：`0.26`
- post_presence_avg：`1.00`
- presence_delta：`0.74`
- persistent_ratio：`1.00`
- low_motion_ratio：`0.85`
- healthy_ratio：`1.00`
- Dashboard：`检测到物体倒伏 / 物体倒伏已确认`

该次复验前 3 个确认窗口未通过，原因均为 `NO_PERSISTENT_CHANGE`，但核心信号已经存在：

| local_id | presence_delta | persistent_ratio | low_motion_ratio | 结果 |
| --- | ---: | ---: | ---: | --- |
| 1 | 0.74 | 1.00 | 0.34 | 未确认 |
| 2 | 0.74 | 1.00 | 0.50 | 未确认 |
| 3 | 0.74 | 1.00 | 0.64 | 未确认 |
| 4 | 0.74 | 1.00 | 0.85 | `OBJECT_TOPPLE` |

这说明系统不是只看“有变化”，还要求变化后的场景足够静止。这个延迟适合作为演示口径：页面先显示“局部变化确认中”，等静止证据足够后显示“物体倒伏已确认”。

## 推荐演示步骤

1. 打开 dashboard，确认三节点在线。
2. 将水瓶直立，按 COM3 复位。
3. 静置 25 秒，等待页面回到 `环境稳定`。
4. 先做挥手负样本：水瓶附近挥手 3-5 秒，离开后静置 8 秒。页面应回到 `环境稳定`，事件记录不出现 `OBJECT_TOPPLE`。
5. 再做瓶倒正样本：轻推水瓶，手离开，瓶子保持倒下。
6. 向评委解释页面状态变化：
   - `局部变化确认中`：系统已经看到 Node 2 相对直立基线明显上升。
   - `物体倒伏已确认`：该变化持续约 10 秒，并且低运动比例达标。
7. 点选 `LOCAL_CHANGE_END` 事件，展示 `presence_delta`、`persistent_ratio`、`low_motion_ratio`、`healthy_ratio`。

## 演示话术

“我们没有把 CSI 说成摄像头式成像，而是用多节点 Wi-Fi 链路响应做相对状态感知。水瓶直立时，Node 2 的 presence 基线约为 0.2；瓶子倒下后，它稳定上升到 1.0。系统不会立刻报警，而是进入 10 秒确认窗口。挥手这类短时动作会被记录为扰动，但不会通过持续变化和静止比例双重判据。只有当变化持续存在且场景静下来，页面才确认物体倒伏。”

## 后续改进

- 保持“确认中 -> 已确认”的 UI 流程，不要只显示最终报警。
- 演示时每个场景前都复位 COM3 并静置 25 秒，避免把上一轮倒伏状态当成新基线。
- 后续外接天线或 1U 板可以提升布置自由度，但当前 PCB 天线已经能支撑桌面微缩演示。

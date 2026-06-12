# Phase 2A Multi-Node Fusion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make one ESP32-S3 coordinator receive compact features from three uniquely identified receiver boards, fuse fresh healthy evidence every 100 ms, and detect a repeatable multi-node impact followed by abnormal stillness.

**Architecture:** ESP-NOW callbacks only copy source MAC and packet bytes into a bounded lock-free queue. The coordinator task decodes packets and feeds two standard-C components: `fusion_core` owns per-node freshness and weighted aggregation, while `fall_detector` owns the impact-then-stillness state machine. The first Phase 2A build deliberately excludes region classification, Web UI, and alarm hardware so the open Phase 1 impact gate can be resolved with a small, testable runtime.

**Tech Stack:** ESP-IDF v5.5.1, ESP32-S3, ESP-NOW, FreeRTOS, C11 lock-free atomics, CMake/CTest, Python 3 `unittest`, PowerShell hardware bring-up.

---

## Scope And Completion Gate

Phase 2A is complete only when all of these are true:

- coordinator receives valid 10 Hz feature streams from receiver node IDs 1, 2, and 3;
- duplicate, out-of-order, invalid, and stale packets do not affect fusion;
- a node becomes stale after 500 ms and offline after 3000 ms;
- one receiver may be disconnected while global motion and presence continue in degraded mode;
- an impact candidate requires at least two fresh healthy nodes within 500 ms;
- an impact followed by recovery returns to normal without an alarm;
- an impact followed by stable presence and low motion reaches `FALL_SUSPECTED`;
- at least 18 of 20 repeatable impact-then-stillness actions are detected;
- at most 2 of 40 negative actions trigger `FALL_SUSPECTED`;
- the formal Phase 1 impact gate is re-run and its result is recorded.

Region fingerprints, trajectory, Web UI, NVS persistence, and physical alarm outputs are outside this plan.

Known gating risk: protocol v1 carries the receiver's aggregate `impact_score`
but not `distance_peak`, `common_mode_peak`, `spatial_residual_peak`, or a
unique impact-event identifier. The first multi-node captures must determine
whether v1 evidence closes the impact gate. If it does not, add a compact
protocol v2 that preserves those event features; do not lower the single-node
impact threshold to force a pass.

## File Structure

```text
firmware/
  sdkconfig.receiver1
  sdkconfig.receiver2
  sdkconfig.receiver3
  components/
    feature_ingress/
      CMakeLists.txt
      include/feature_ingress.h
      feature_ingress.c
    fusion_core/
      CMakeLists.txt
      include/fusion_core.h
      fusion_core.c
    fall_detector/
      CMakeLists.txt
      include/fall_detector.h
      fall_detector.c
    radio_link/
      include/radio_link.h
      radio_link.c
  main/
    CMakeLists.txt
    app_main.c
tests/
  host/
    CMakeLists.txt
    test_feature_ingress.c
    test_fusion_core.c
    test_fall_detector.c
  python/
    test_capture_serial.py
    test_firmware_config.py
tools/
  capture_serial.py
docs/bringup/
  phase-2a-four-board-checklist.md
```

`feature_ingress`, `fusion_core`, and `fall_detector` may include only standard C headers. `radio_link` remains the ESP-IDF adapter. `app_main.c` owns protocol decoding, runtime scheduling, and structured serial output, but no fusion mathematics.

## Reusable Commands

Run host tests from the ASCII mirror because the installed MinGW toolchain cannot reliably build from the Chinese workspace path:

```powershell
git -C C:\codex-wifi-sensing fetch D:\WiFi感知 codex/phase-1-single-link-csi
git -C C:\codex-wifi-sensing reset --hard FETCH_HEAD
cmake -S C:\codex-wifi-sensing\tests\host -B C:\codex-wifi-sensing\build\host-phase2a -G "MinGW Makefiles"
cmake --build C:\codex-wifi-sensing\build\host-phase2a
ctest --test-dir C:\codex-wifi-sensing\build\host-phase2a --output-on-failure
```

Run strict host tests:

```powershell
cmake -S C:\codex-wifi-sensing\tests\host -B C:\codex-wifi-sensing\build\host-phase2a-strict -G "MinGW Makefiles" -DCMAKE_C_FLAGS="-Wall -Wextra -Werror -pedantic"
cmake --build C:\codex-wifi-sensing\build\host-phase2a-strict
ctest --test-dir C:\codex-wifi-sensing\build\host-phase2a-strict --output-on-failure
```

Run Python tests:

```powershell
E:\software\anaconda3\python.exe -m unittest discover -s tests\python -v
```

## Task 1: Bounded Feature Ingress Queue

**Files:**
- Create: `firmware/components/feature_ingress/CMakeLists.txt`
- Create: `firmware/components/feature_ingress/include/feature_ingress.h`
- Create: `firmware/components/feature_ingress/feature_ingress.c`
- Create: `tests/host/test_feature_ingress.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Write failing queue tests**

Define tests proving FIFO order, complete source-MAC and payload copying, null-argument safety, 16-packet burst absorption, drop-oldest overflow behavior, and unsigned ticket wrap. Use this public shape in the test:

```c
#define FEATURE_INGRESS_QUEUE_CAPACITY 16U
#define FEATURE_INGRESS_MAX_PACKET_SIZE 64U

typedef struct {
    uint8_t source_mac[6];
    uint8_t payload[FEATURE_INGRESS_MAX_PACKET_SIZE];
    uint8_t length;
    uint32_t received_ms;
} feature_ingress_frame_t;

void feature_ingress_queue_init(feature_ingress_queue_t *queue);
void feature_ingress_queue_push_drop_oldest(feature_ingress_queue_t *queue,
                                            const feature_ingress_frame_t *frame);
bool feature_ingress_queue_pop(feature_ingress_queue_t *queue,
                               feature_ingress_frame_t *frame);
uint32_t feature_ingress_queue_overflows(const feature_ingress_queue_t *queue);
```

- [ ] **Step 2: Verify the new test is RED**

Run the ordinary host commands. Expected: compilation fails because `feature_ingress.h` does not exist.

- [ ] **Step 3: Implement the queue**

Mirror the proven ticket/state approach in `csi_frame_queue.c`, but store `feature_ingress_frame_t`. Keep push bounded and non-blocking, drop the oldest unread slot on overflow, and require lock-free 32-bit atomics with `_Static_assert`.

- [ ] **Step 4: Verify ordinary and strict host tests are GREEN**

Run ordinary and strict host commands. Expected: all existing tests plus `feature_ingress` pass.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/feature_ingress tests/host
git commit -m "feat: add bounded feature ingress queue"
```

## Task 2: Per-Node Freshness And Weighted Fusion

**Files:**
- Create: `firmware/components/fusion_core/CMakeLists.txt`
- Create: `firmware/components/fusion_core/include/fusion_core.h`
- Create: `firmware/components/fusion_core/fusion_core.c`
- Create: `tests/host/test_fusion_core.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Write failing fusion tests**

Test node IDs 1 through 3, rejection of node ID 0 and 4, duplicate and out-of-order sequence rejection, sequence wrap from 65535 to 0, and these freshness boundaries:

```c
enum {
    FUSION_NODE_COUNT = 3,
    FUSION_STALE_AFTER_MS = 500,
    FUSION_OFFLINE_AFTER_MS = 3000
};

typedef enum {
    FUSION_NODE_NEVER_SEEN = 0,
    FUSION_NODE_ACTIVE,
    FUSION_NODE_STALE,
    FUSION_NODE_OFFLINE
} fusion_node_status_t;

typedef struct {
    float motion;
    float presence;
    float impact;
    float total_weight;
    uint8_t active_nodes;
    uint8_t stale_nodes;
    uint8_t offline_nodes;
    uint8_t impact_nodes;
    bool degraded;
} fusion_snapshot_t;

void fusion_core_init(fusion_core_t *core);
bool fusion_core_push(fusion_core_t *core,
                      uint8_t node_id,
                      const sensing_feature_t *feature,
                      uint32_t received_ms);
void fusion_core_snapshot(const fusion_core_t *core,
                          uint32_t now_ms,
                          fusion_snapshot_t *snapshot);
```

Prove an update is active at age 500 ms and stale at 501 ms; stale at age 3000 ms and offline at 3001 ms. Prove weighted motion, presence, and impact use:

```text
node_weight = quality_score * (1 - loss_rate)
aggregate = sum(node_weight * score) / sum(node_weight)
```

Stale, offline, non-finite, and zero-weight inputs contribute zero. Set `impact_nodes` to the number of active nodes whose `impact_score >= 0.40`. Set `degraded` whenever fewer than three nodes are active.

- [ ] **Step 2: Verify the new test is RED**

Run ordinary host commands. Expected: compilation fails because `fusion_core.h` does not exist.

- [ ] **Step 3: Implement minimal deterministic fusion**

Store only the latest accepted feature, its 16-bit wire sequence, and coordinator receive time for each node. Compare sequence numbers using signed 16-bit modular difference. Clamp every score and health factor to `[0, 1]`. Do not compare receiver-local timestamps across boards; freshness uses coordinator `received_ms`.

- [ ] **Step 4: Verify ordinary and strict host tests are GREEN**

Run ordinary and strict host commands. Expected: all tests pass without warnings.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/fusion_core tests/host
git commit -m "feat: add deterministic three-node fusion"
```

## Task 3: Impact-Then-Stillness State Machine

**Files:**
- Create: `firmware/components/fall_detector/CMakeLists.txt`
- Create: `firmware/components/fall_detector/include/fall_detector.h`
- Create: `firmware/components/fall_detector/fall_detector.c`
- Create: `tests/host/test_fall_detector.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Write failing state-machine tests**

Use this API and explicit state timing:

```c
typedef enum {
    FALL_STATE_NORMAL = 0,
    FALL_STATE_IMPACT_CANDIDATE,
    FALL_STATE_POST_IMPACT_VERIFY,
    FALL_STATE_FALL_SUSPECTED
} fall_state_t;

typedef struct {
    float motion;
    float presence;
    uint8_t impact_nodes;
    uint8_t active_nodes;
    bool degraded;
} fall_observation_t;

void fall_detector_init(fall_detector_t *detector);
fall_state_t fall_detector_update(fall_detector_t *detector,
                                  const fall_observation_t *observation,
                                  uint32_t now_ms);
void fall_detector_reset(fall_detector_t *detector);
```

Test these behaviors:

- one impact node never leaves `NORMAL`;
- two impact nodes enter `IMPACT_CANDIDATE`;
- two-node confirmation on two consecutive 100 ms buckets enters `POST_IMPACT_VERIFY`;
- loss of confirmation for more than 500 ms returns to `NORMAL`;
- motion at or above 0.30 during verification returns to `NORMAL`;
- presence below 0.50 during verification returns to `NORMAL`;
- continuous motion below 0.20 and presence at or above 0.50 reaches `FALL_SUSPECTED` 10 seconds after the first confirmed impact;
- a 300 ms high-motion gap resets the stillness timer;
- fewer than two active nodes cannot create or retain a suspected-fall alarm;
- manual reset returns `FALL_SUSPECTED` to `NORMAL`.

- [ ] **Step 2: Verify the new test is RED**

Run ordinary host commands. Expected: compilation fails because `fall_detector.h` does not exist.

- [ ] **Step 3: Implement the state machine**

Centralize thresholds in `fall_detector.c`:

```c
#define FALL_IMPACT_CONFIRM_BUCKETS 2U
#define FALL_IMPACT_CONFIRM_WINDOW_MS 500U
#define FALL_RECOVERY_MOTION_THRESHOLD 0.30f
#define FALL_STILL_MOTION_THRESHOLD 0.20f
#define FALL_PRESENCE_THRESHOLD 0.50f
#define FALL_STILLNESS_REQUIRED_MS 10000U
```

Use unsigned time differences so millisecond counter wrap remains defined. Never promote a degraded single-node observation into `FALL_SUSPECTED`.

- [ ] **Step 4: Verify ordinary and strict host tests are GREEN**

Run ordinary and strict host commands. Expected: all tests pass without warnings.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/fall_detector tests/host
git commit -m "feat: add multi-node impact stillness detector"
```

## Task 4: ESP-NOW Receive Adapter And Coordinator Runtime

**Files:**
- Modify: `firmware/components/radio_link/include/radio_link.h`
- Modify: `firmware/components/radio_link/radio_link.c`
- Modify: `firmware/main/CMakeLists.txt`
- Modify: `firmware/main/Kconfig.projbuild`
- Modify: `firmware/main/app_main.c`
- Modify: `firmware/sdkconfig.coordinator`

- [ ] **Step 1: Add the receive callback contract**

Add this adapter API:

```c
typedef void (*radio_link_receive_callback_t)(const uint8_t source_mac[RADIO_LINK_MAC_LENGTH],
                                              const uint8_t *data,
                                              size_t length,
                                              void *context);

esp_err_t radio_link_register_receive_callback(radio_link_receive_callback_t callback,
                                               void *context);
```

Return `ESP_ERR_INVALID_ARG` for a null callback and `ESP_ERR_INVALID_STATE` before initialization or on receiver-role images.

- [ ] **Step 2: Implement the ESP-NOW callback bridge**

Register `esp_now_register_recv_cb` only for the coordinator. The ESP-NOW callback must call the registered adapter callback and do no logging, protocol decoding, allocation, blocking, or fusion. Copying into `feature_ingress_queue_t` happens in the `app_main.c` adapter callback.

- [ ] **Step 3: Integrate the coordinator pipeline**

Extend the coordinator runtime with:

```c
typedef struct {
    feature_ingress_queue_t ingress;
    fusion_core_t fusion;
    fall_detector_t fall_detector;
    uint32_t decode_errors;
    uint32_t rejected_features;
} coordinator_runtime_t;
```

On every loop, drain at most eight ingress frames. Accept only packets of `FEATURE_PROTOCOL_V1_PACKET_SIZE`, decode through `feature_protocol_decode`, require node IDs 1 through 3, and feed `fusion_core_push` using coordinator receive time. Every 100 ms, take a snapshot, update `fall_detector`, and print:

```text
FUSION,motion=0.00,presence=0.00,impact=0.00,active=0,stale=0,offline=0,impact_nodes=0,degraded=1,state=NORMAL
```

Extend coordinator health output with ingress overflows, decode errors, and rejected features:

```text
HEALTH,role=coordinator,tx_pps=100,send_failures=0,ingress_overflows=0,decode_errors=0,rejected_features=0
```

Preserve the existing 100 PPS probe loop and receiver behavior.

Bind each node ID to a configured factory station MAC. Reject unknown source
MACs and MAC/node-ID mismatches before they can vote in fusion. Leave a node
unconfigured until its factory MAC has been physically identified.

- [ ] **Step 4: Build isolated coordinator and receiver images**

Sync the commit to `C:\codex-wifi-idf-build`, then build separate coordinator and receiver directories using the established isolated-role process in `docs/bringup/phase-1-hardware-checklist.md`. Expected: both builds complete; generated headers contain only the intended role.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/radio_link firmware/main
git commit -m "feat: receive and fuse node features on coordinator"
```

## Task 5: Unique Receiver Images And Configuration Proof

**Files:**
- Create: `firmware/sdkconfig.receiver1`
- Create: `firmware/sdkconfig.receiver2`
- Create: `firmware/sdkconfig.receiver3`
- Delete: `firmware/sdkconfig.receiver`
- Modify: `tests/python/test_firmware_config.py`

- [ ] **Step 1: Write failing configuration tests**

Add Python assertions that all three receiver config files select only the receiver role and contain exactly one unique ID:

```python
expected = {
    "sdkconfig.receiver1": 1,
    "sdkconfig.receiver2": 2,
    "sdkconfig.receiver3": 3,
}
for name, node_id in expected.items():
    text = (ROOT / "firmware" / name).read_text(encoding="utf-8")
    self.assertIn("CONFIG_SENSING_ROLE_RECEIVER=y", text)
    self.assertIn("# CONFIG_SENSING_ROLE_COORDINATOR is not set", text)
    self.assertIn(f"CONFIG_SENSING_NODE_ID={node_id}", text)
```

- [ ] **Step 2: Verify the Python test is RED**

Run Python tests. Expected: failure because the three config files do not exist.

- [ ] **Step 3: Add the three receiver configs**

Each file must contain the receiver role and its unique node ID. Keep all shared channel, coordinator MAC, rate, and calibration settings in `sdkconfig.defaults`.

- [ ] **Step 4: Build all four images and prove generated roles and node IDs**

Build coordinator, receiver1, receiver2, and receiver3 in four isolated build directories. Inspect each generated `sdkconfig.h`. Expected: one coordinator, three receivers with IDs 1, 2, and 3, and no role ambiguity.

- [ ] **Step 5: Commit**

```powershell
git add firmware/sdkconfig.receiver1 firmware/sdkconfig.receiver2 firmware/sdkconfig.receiver3 tests/python/test_firmware_config.py
git rm firmware/sdkconfig.receiver
git commit -m "build: add unique three-receiver configurations"
```

## Task 6: Capture Parser Support For Fusion Evidence

**Files:**
- Modify: `tools/capture_serial.py`
- Modify: `tests/python/test_capture_serial.py`

- [ ] **Step 1: Write failing parser tests**

Add one valid `FUSION` line and prove the JSON record preserves numeric scores, node counts, degraded boolean, and state string. Add malformed numeric and unknown-state cases and prove they are recorded as raw lines rather than trusted structured fusion records.

- [ ] **Step 2: Verify the parser test is RED**

Run Python tests. Expected: the valid fusion line is not parsed into the required structured fields.

- [ ] **Step 3: Implement strict `FUSION` parsing**

Accept states `NORMAL`, `IMPACT_CANDIDATE`, `POST_IMPACT_VERIFY`, and `FALL_SUSPECTED`. Require every field emitted by Task 4. Preserve all raw serial text regardless of parser outcome.

- [ ] **Step 4: Verify Python tests are GREEN**

Run Python tests. Expected: all parser and configuration tests pass.

- [ ] **Step 5: Commit**

```powershell
git add tools/capture_serial.py tests/python/test_capture_serial.py
git commit -m "feat: capture structured fusion evidence"
```

## Task 7: Four-Board Hardware Bring-Up And Acceptance

**Files:**
- Create: `docs/bringup/phase-2a-four-board-checklist.md`
- Modify: `docs/bringup/phase-1-7ed448e-acceptance-report.md`
- Modify: `progress.md`
- Modify: `task_plan.md`
- Modify: `docs/handoffs/current-context.md`

- [ ] **Step 1: Write the four-board checklist**

The checklist must enforce the existing physical coordination protocol: explain each action, wait for explicit readiness, announce capture start, wait for explicit completion, then label and analyze. Record all four ports, factory MACs, node IDs, firmware hashes, board coordinates, antenna orientations, and capture filenames.

- [ ] **Step 2: Prove three-node transport and health**

Flash the four isolated images. Keep the desktop scene empty for calibration. Capture at least five minutes and require:

```text
coordinator tx: 95-105 PPS
each receiver CSI: at least 80 PPS average
each receiver feature stream: 8-12 Hz
coordinator ingress overflows: 0
coordinator decode errors: 0
all three nodes active after calibration
no unexpected reset or crash
```

- [ ] **Step 3: Prove degraded operation**

Disconnect one receiver only after an explicit start instruction. Require stale status by 501 ms, offline status by 3001 ms, `degraded=1`, and continued global motion/presence output from the remaining two receivers. Reconnect and require automatic return to three active nodes.

- [ ] **Step 4: Run the repeatable event matrix**

Use a mechanical bottle-tip fixture with a fixed release position and fixed final resting location. Preserve independent action markers and raw logs:

```text
20 impact followed by at least 12 s stillness: at least 18 FALL_SUSPECTED
20 impact followed by immediate recovery: 0 FALL_SUSPECTED
20 normal fast movements without impact/stillness: at most 2 FALL_SUSPECTED
```

Do not lower the single-node impact threshold to force a pass. Tune only from preserved before-and-after captures.

- [ ] **Step 5: Re-run the formal Phase 1 impact gate and record the decision**

Update the Phase 1 report with the multi-node evidence. Mark the formal Phase 1 gate complete only if repeatable impact discrimination now passes. Record Phase 2A pass/fail honestly, including remaining false-positive and recall limitations.

- [ ] **Step 6: Commit**

```powershell
git add docs/bringup progress.md task_plan.md docs/handoffs/current-context.md
git commit -m "test: record phase 2a four-board acceptance"
```

## Final Verification

Run and record:

```powershell
ctest --test-dir C:\codex-wifi-sensing\build\host-phase2a --output-on-failure
ctest --test-dir C:\codex-wifi-sensing\build\host-phase2a-strict --output-on-failure
E:\software\anaconda3\python.exe -m unittest discover -s tests\python -v
git status --short
```

Expected: all tests pass, all four isolated ESP-IDF images build, hardware evidence satisfies the completion gate, and the worktree contains no unexplained changes.

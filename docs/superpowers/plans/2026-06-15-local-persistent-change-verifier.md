# Local Persistent Change Verifier Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an explainable coordinator-side verifier that detects a persistent environmental change on one healthy sensing link without turning transient hand waves into alarms.

**Architecture:** A new standard-C `local_change` component owns per-node rolling baselines, candidate debounce, ten-second verification, and verdicts. `fusion_core` exposes active-node presence values, while `app_main.c` feeds snapshots to the verifier and reports structured events. Existing event episode, global outcome, and legacy fall paths remain unchanged.

**Tech Stack:** C11, ESP-IDF v5.5.1, CMake/CTest host tests, Python `unittest`, protocol-v1 structured serial records.

---

### Task 1: Add The Local Change Component

**Files:**
- Create: `firmware/components/local_change/include/local_change.h`
- Create: `firmware/components/local_change/local_change.c`
- Create: `firmware/components/local_change/CMakeLists.txt`
- Create: `tests/host/test_local_change.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Write failing host tests for the public behavior**

Define observations containing fused motion, three node presence values, and
three node-active flags. Test:

- a single node changing from `0.20` to `1.00` starts verification after a
  500 ms debounce and completes as `LOCAL_PERSISTENT_CHANGE`;
- a transient node peak that returns to baseline completes as
  `RECOVERED_OR_UNCHANGED`;
- high fused motion prevents a persistent verdict;
- a long sample gap or unhealthy candidate node yields
  `INSUFFICIENT_EVIDENCE`;
- simultaneous candidates select the largest baseline delta;
- persistent results lock all baseline learning until reinitialization;
- elapsed-time calculations survive `uint32_t` wrap.

- [ ] **Step 2: Run the focused test and verify RED**

Run:

```powershell
cmake -S tests/host -B build/host
cmake --build build/host --target test_local_change
```

Expected: configuration or compilation fails because `local_change.h` and the
component implementation do not exist.

- [ ] **Step 3: Implement the minimal component**

Expose:

```c
void local_change_init(local_change_verifier_t *verifier);
bool local_change_update(local_change_verifier_t *verifier,
                         const local_change_observation_t *observation,
                         uint32_t now_ms,
                         local_change_event_t *event);
local_change_state_t local_change_state(const local_change_verifier_t *verifier);
uint8_t local_change_active_node(const local_change_verifier_t *verifier);
const local_change_summary_t *local_change_latest(
    const local_change_verifier_t *verifier);
```

Use fixed-size arrays and no allocation. Emit a start event when candidate
debounce succeeds and an end event after ten seconds. Count only intervals at
or below the maximum sample gap. Freeze baselines during candidate debounce,
verification, and after a persistent verdict.

- [ ] **Step 4: Run the focused test and full host suite**

Run:

```powershell
cmake --build build/host --target test_local_change
ctest --test-dir build/host --output-on-failure
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/local_change tests/host
git commit -m "feat: add local persistent change verifier"
```

### Task 2: Expose Per-Node Presence From Fusion

**Files:**
- Modify: `firmware/components/fusion_core/include/fusion_core.h`
- Modify: `firmware/components/fusion_core/fusion_core.c`
- Modify: `tests/host/test_fusion_core.c`

- [ ] **Step 1: Write failing fusion tests**

Extend tests to assert that `fusion_snapshot_t.node_presence[index]` equals the
clamped presence score for an active node and remains zero for stale, offline,
or never-seen nodes.

- [ ] **Step 2: Run the focused test and verify RED**

Run:

```powershell
cmake --build build/host --target test_fusion_core
```

Expected: compilation fails because `node_presence` is absent.

- [ ] **Step 3: Implement the minimal fusion change**

Add:

```c
float node_presence[FUSION_NODE_COUNT];
```

Populate it only in the active-node branch of `fusion_core_snapshot()`.

- [ ] **Step 4: Run focused and full host tests**

Run:

```powershell
cmake --build build/host --target test_fusion_core
ctest --test-dir build/host --output-on-failure
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/fusion_core tests/host/test_fusion_core.c
git commit -m "feat: expose per-node fusion presence"
```

### Task 3: Integrate Local Verification And Structured Records

**Files:**
- Modify: `firmware/main/CMakeLists.txt`
- Modify: `firmware/main/app_main.c`
- Modify: `tools/capture_serial.py`
- Modify: `tests/python/test_capture_serial.py`

- [ ] **Step 1: Write failing strict-parser tests**

Add valid examples for:

```text
EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=1,node=3,device_ms=1000,baseline_presence=0.20,baseline_samples=50
EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=1,node=3,device_ms=11000,outcome=LOCAL_PERSISTENT_CHANGE,reason=PERSISTENT_NODE_CHANGE_AND_STILLNESS,duration_ms=10000,baseline_presence=0.20,baseline_samples=50,post_presence_avg=1.00,presence_delta=0.80,persistent_ratio=1.00,low_motion_ratio=1.00,healthy_ratio=1.00
```

Extend `FUSION` records with:

```text
local_id=1,local_state=VERIFYING,local_node=3,local_verdict=NONE,local_reason=COLLECTING
```

Test malformed node IDs, missing fields, invalid state combinations, and
non-finite scores.

- [ ] **Step 2: Run parser tests and verify RED**

Run:

```powershell
python -m unittest tests.python.test_capture_serial -v
```

Expected: new records are rejected or missing required parsed fields.

- [ ] **Step 3: Extend the parser**

Add strict schemas and enum values for local start/end records. Preserve
acceptance of old `FUSION` lines that do not contain local fields, while
requiring the complete local-field group when any local field is present.

- [ ] **Step 4: Connect the component to the coordinator**

Add `local_change_verifier_t` to `coordinator_runtime_t`. For each fusion
snapshot:

```c
local_change_observation_t local_observation = {
    .motion = snapshot.motion,
};
memcpy(local_observation.node_presence,
       snapshot.node_presence,
       sizeof(local_observation.node_presence));
```

Set active flags from fusion node status, call `local_change_update()`, emit
start/end records, and append current local state to `FUSION`. Do not change
existing event, global outcome, or legacy fall decisions.

- [ ] **Step 5: Run Python and host regression tests**

Run:

```powershell
python -m unittest discover -s tests/python -v
ctest --test-dir build/host --output-on-failure
```

Expected: all tests pass.

- [ ] **Step 6: Commit**

```powershell
git add firmware/main tools/capture_serial.py tests/python/test_capture_serial.py
git commit -m "feat: report local persistent changes"
```

### Task 4: Build, Review, And Prepare Hardware Validation

**Files:**
- Create: `docs/bringup/phase-2a-local-change-build-report.md`
- Modify: `docs/handoffs/current-context.md`
- Modify: `progress.md`

- [ ] **Step 1: Run complete host and Python verification**

Run:

```powershell
ctest --test-dir build/host --output-on-failure
python -m unittest discover -s tests/python -v
```

Expected: all tests pass with no warnings or parser regressions.

- [ ] **Step 2: Perform an isolated ESP-IDF coordinator build**

Use the established ASCII build mirror and isolated coordinator build
configuration. Verify the generated configuration contains only the
coordinator role and the three expected receiver MAC bindings.

- [ ] **Step 3: Review the change**

Review specifically for:

- baseline contamination during candidate debounce;
- out-of-range node indexing;
- time-wrap and long-gap handling;
- accidental semantic coupling to confirmed-fall output;
- structured-record backward compatibility;
- RAM use and allocation-free behavior.

- [ ] **Step 4: Record build evidence**

Document commit, image path, image size, SHA-256, test counts, configured MACs,
and the exact hardware acceptance procedure.

- [ ] **Step 5: Commit**

```powershell
git add docs/bringup/phase-2a-local-change-build-report.md docs/handoffs/current-context.md progress.md
git commit -m "docs: record local change build proof"
```

### Task 5: Flash COM3 And Validate The Same Scene

**Files:**
- Create: `docs/bringup/phase-2a-local-change-hardware-report.md`

- [ ] **Step 1: Flash only COM3**

Read COM3 MAC before flashing, verify it remains `dc:b4:d9:2b:dc:28`, flash
the final coordinator image, and verify the flashed hash.

- [ ] **Step 2: Re-establish an upright baseline**

Return the bottle upright, reset COM3, keep all receiver boards fixed, and
capture at least 20 seconds. Acceptance: three active nodes, no local verdict,
and ready node baselines.

- [ ] **Step 3: Run the normal-wave negative check**

Perform the same normal-amplitude wave above the bottle. Acceptance: transient
evidence is allowed, but no `LOCAL_PERSISTENT_CHANGE` verdict.

- [ ] **Step 4: Run the bottle-fall positive check**

Tip the bottle from the same upright position and leave it down for at least
15 seconds. Acceptance: one local verification starts and ends as
`LOCAL_PERSISTENT_CHANGE`, identifying the strongest affected node.

- [ ] **Step 5: Record and commit hardware evidence**

Document capture paths, event records, before/after values, verdicts, and
remaining limitations.

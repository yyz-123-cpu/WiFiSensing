# Explainable Event Episodes Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a coordinator-side event episode tracker that explains and classifies short multi-node disturbances using the existing protocol v1 data.

**Architecture:** A new standard-C `event_episode` component consumes a fusion snapshot every 100 ms and emits bounded episode summaries. `fusion_core` exposes the already-received per-node motion and impact values, while `app_main` publishes backward-compatible `FUSION` diagnostics plus `EPISODE_START` and `EPISODE_END` records.

**Tech Stack:** C11, ESP-IDF 5.5.1, CMake/CTest, existing host-test harness

---

### Task 1: Expose Node Scores in Fusion Snapshots

**Files:**
- Modify: `firmware/components/fusion_core/include/fusion_core.h`
- Modify: `firmware/components/fusion_core/fusion_core.c`
- Test: `tests/host/test_fusion_core.c`

- [ ] Add failing assertions that active node motion and impact scores appear in
  their node-indexed snapshot slots while stale/offline slots remain zero.
- [ ] Run `test_fusion_core` and verify the new assertions fail.
- [ ] Add fixed-size `node_motion` and `node_impact` arrays to
  `fusion_snapshot_t` and populate them only for active nodes.
- [ ] Run ordinary and strict `fusion_core` tests and verify they pass.

### Task 2: Implement Event Episode Tracker

**Files:**
- Create: `firmware/components/event_episode/include/event_episode.h`
- Create: `firmware/components/event_episode/event_episode.c`
- Create: `firmware/components/event_episode/CMakeLists.txt`
- Create: `tests/host/test_event_episode.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] Write failing tests for null safety, quiet observations, hand-wave-shaped
  `SUSTAINED_MOTION`, bottle-shaped `IMPACT_LIKE`, maximum-duration closure,
  and 32-bit time wrap.
- [ ] Run `test_event_episode` and verify it fails because the component is
  missing.
- [ ] Implement the smallest fixed-memory tracker satisfying the design spec.
- [ ] Run ordinary and strict `event_episode` tests and verify they pass.

### Task 3: Publish Explainable Coordinator Logs

**Files:**
- Modify: `firmware/main/CMakeLists.txt`
- Modify: `firmware/main/app_main.c`

- [ ] Initialize and update the episode tracker from every fusion snapshot.
- [ ] Keep existing `FUSION` fields and append episode state, verdict, and
  reason.
- [ ] Emit one `EPISODE_START` and one `EPISODE_END` record for every completed
  episode.
- [ ] Extend `tools/capture_serial.py` to preserve strict `EVENT` records while
  continuing to accept legacy `FUSION` records.
- [ ] Build the coordinator firmware and verify the feature protocol remains v1.

### Task 4: Regression Verification

**Files:**
- Modify only if a test exposes a defect.

- [ ] Run all ordinary host CTests.
- [ ] Run all strict host CTests with `-Wall -Wextra -Werror -pedantic`.
- [ ] Run the Python tests.
- [ ] Build the coordinator firmware.
- [ ] Record results and commit the focused change.

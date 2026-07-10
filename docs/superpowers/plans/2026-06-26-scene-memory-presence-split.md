# Scene Memory / Presence Split Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Split live disturbance (`P`) from persistent scene state so object placement/removal is understandable and static RSSI memory does not keep a node visually "occupied" forever.

**Architecture:** Receiver firmware keeps `presence_score` as a live disturbance score by allowing quiet RSSI-only references to adapt and by releasing smoothed presence faster when the target drops. The coordinator/local-change events remain the source of truth for static object changes, while the dashboard derives a per-node scene-memory layer from signed `presence_delta`.

**Tech Stack:** ESP-IDF C components, host C tests, Python dashboard reducer tests, vanilla JS dashboard.

---

### Task 1: Receiver Presence Recovery

**Files:**
- Modify: `firmware/components/sensing_core/sensing_core.c`
- Modify: `tests/host/test_sensing_core.c`

- [x] Add a failing host test showing RSSI-only static occupancy enters below the alarm threshold, then adapts during a quiet static scene and releases below `0.30`.
- [x] Implement quiet RSSI reference adaptation only for RSSI-only static occupancy, not while CSI residual/motion is active.
- [x] Add a faster quiet release path for `smoothed_presence` when target presence is below the current smoothed value and motion is low.
- [x] Run host sensing tests and full host CTest.

### Task 2: Dashboard Scene Memory

**Files:**
- Modify: `dashboard/state.py`
- Modify: `tests/python/test_dashboard_state.py`
- Modify: `dashboard/static/app.js`
- Modify: `dashboard/static/index.html`
- Modify: `dashboard/static/styles.css`

- [x] Add reducer tests for `STATIC_OBJECT_CHANGE` with positive delta as object added and negative delta as object removed.
- [x] Store per-node scene memory in snapshots, including state, node, signed delta, timestamp, and display text.
- [x] Show the scene-memory state in the node list and an overview card without treating static changes as alarms.
- [x] Run focused Python dashboard tests and JS syntax check.

### Task 3: Context Record

**Files:**
- Modify: `docs/handoffs/current-context.md`

- [x] Record the behavior change, tests, and flashing implication: receiver firmware must be reflashed for Task 1, dashboard restart is enough for Task 2.

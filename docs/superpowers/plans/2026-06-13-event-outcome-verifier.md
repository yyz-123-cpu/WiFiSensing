# Event Outcome Verifier Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a coordinator-side second-stage verifier that binds post-event persistent presence and low-motion evidence to an explainable event episode.

**Architecture:** A new standard-C `event_outcome` component owns baseline acquisition, disturbance holdoff, ten-second verification, and outcome summaries. `app_main.c` connects completed eligible event episodes to the verifier and emits structured records, while `capture_serial.py` strictly preserves those records.

**Tech Stack:** ESP-IDF v5.5.1, ESP32-S3, standard C, CMake/CTest, Python `unittest`.

---

## File Structure

```text
firmware/components/event_outcome/
  CMakeLists.txt
  include/event_outcome.h
  event_outcome.c
firmware/main/
  CMakeLists.txt
  app_main.c
tests/host/
  CMakeLists.txt
  test_event_outcome.c
  test_event_episode.c
tests/python/
  test_capture_serial.py
tools/
  capture_serial.py
```

## Task 1: Pure-C Outcome Verifier

- [ ] Add failing host tests for baseline holdoff, hand-wave recovery,
  bottle-fall persistent change, poor health, missing baseline, null safety,
  and timer wraparound.
- [ ] Run the focused host target and verify RED because `event_outcome` does
  not exist.
- [ ] Implement the minimal bounded-memory verifier and string-name helpers.
- [ ] Run focused, ordinary, and strict host tests and verify GREEN.
- [ ] Commit the pure-C component.

## Task 2: Conservative Episode Semantics

- [ ] Change existing episode tests so peak ordering no longer produces
  `SUSTAINED_MOTION` or `IMPACT_LIKE`.
- [ ] Run the focused event-episode test and verify RED.
- [ ] Make shape-only completed episodes conservatively `UNKNOWN` while
  preserving all measured shape fields.
- [ ] Run ordinary and strict host tests and verify GREEN.
- [ ] Commit the semantic correction.

## Task 3: Coordinator And Capture Integration

- [ ] Add failing Python parser tests for valid and malformed `OUTCOME_START`
  and `OUTCOME_END` records.
- [ ] Run Python tests and verify RED.
- [ ] Integrate `event_outcome` into the coordinator and emit structured
  outcome records tied to `episode_id`.
- [ ] Extend strict serial parsing for outcome records without changing
  protocol v1.
- [ ] Run host and Python tests and verify GREEN.
- [ ] Commit the integration.

## Task 4: Build And Hardware Gate

- [ ] Build the coordinator with ESP-IDF v5.5.1 from the ASCII detached
  worktree and record image size and hash.
- [ ] Review the final diff for bounded memory, timer wraparound, conservative
  verdict behavior, and parser strictness.
- [ ] Flash only COM3 after explicit operator readiness.
- [ ] Run empty-scene, hand-wave, and bottle-fall controlled captures with the
  physical coordination protocol.
- [ ] Record the acceptance result before enabling any alarm action.

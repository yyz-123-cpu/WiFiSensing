# Algorithm Hardening and Edge AI Completion Plan

## Objective

Turn the current ESP32-S3 Wi-Fi CSI prototype into a reproducible competition
system with one authoritative codebase, stable three-link sensing, one
explainable event pipeline, honest edge-AI deployment, and measured acceptance
results.

This file is the persistent execution order. Work proceeds phase by phase. A
later phase must not be used to hide an unmet acceptance gate in an earlier
phase.

## Truth Constraints

- `D:\WiFi感知` is the GitHub/main integration repository.
- `D:\WiFiSensing` contains the latest final-field work and is treated as a
  read-only evidence source until its changes are inventoried and migrated.
- Existing changes in either repository must never be overwritten or discarded.
- Current firmware is rule-based edge inference. The repository does not yet
  contain a deployed `.espdl` model.
- The current independent holdout baseline is 56% accuracy. Values such as
  92.43%, 232 ms, and 127 KB remain targets until reproduced on the board.
- Algorithm changes must first be checked against Espressif's official CSI and
  ESP-DL implementations or relevant published work, then validated locally.
- Threshold tuning without recorded evidence is not an accepted fix.

## Execution Order

### Phase 0 - Reconcile the Source of Truth

Status: COMPLETE

Tasks:

- [x] Preserve the dirty final-field repository and create a file-level change
      inventory without modifying it.
- [x] Classify each difference as firmware algorithm, field configuration,
      dashboard, test, data/evidence, generated build output, or unrelated.
- [x] Migrate reviewed source, tests, and documentation into `D:\WiFi感知` in
      small logical changes; do not copy build directories or runtime logs.
- [x] Update the final topology to TX COM9, N1 COM6, N2 COM12, N3 COM13 and keep
      the topology configurable rather than hard-coding it in algorithms.
- [x] Correct README/report claims so measured values and target values are
      visibly separated.
- [x] Run all host and Python tests from an ASCII build path, then push the
      reconciled main branch.

Acceptance gate:

- One authoritative repository contains every reviewed final-field source
  change and no generated build output.
- Git history preserves the migration as reviewable logical commits.
- Host tests and Python tests pass, and the exact counts are recorded.

### Phase 1 - Stabilize CSI Features

Status: IN PROGRESS - Phase 1A software gate complete; hardware smoke pending

Tasks:

- [x] Retain the three-frame median filter, residual reference, quiet release,
      and quiet RSSI rebase from final-field testing.
- [x] Replace tiny standard-deviation scaling with robust MAD/IQR scaling and a
      quantization-aware floor.
- [x] Reject dead, saturated, and persistently noisy subcarriers; select healthy
      carriers using stability and spectral distribution.
- [ ] Add a versioned evidence-generated task-usefulness profile.
- [ ] Add frame-level common-gain/RSSI normalization and use noise floor/SNR in
      quality estimation.
- [ ] Convert frame-count windows to timestamped windows or a fixed-rate feature
      timeline.
- [ ] Add a slow quiet-environment reference that freezes during events while
      keeping static scene memory separate.

Acceptance gate:

- Ten-minute empty-field run has less than 1% false activity.
- No receiver remains high after an object is removed and the quiet recovery
  interval has elapsed.
- Feature timing remains equivalent while packet rates vary from 50 to 100 PPS.

### Phase 2 - Unify Three-Link Fusion and Event Semantics

Status: PENDING

Tasks:

- [ ] Define effective receivers with quality hysteresis; zero/near-zero weight
      receivers must not count as healthy support.
- [ ] Use weighted impact consensus and require at least two effective receivers
      for high-confidence topple/fall-like escalation.
- [ ] Implement real `IMPACT_LIKE` and `SUSTAINED_MOTION` episode verdicts.
- [ ] Replace competing detector lifecycles with one event flow:
      `IDLE -> DISTURBANCE -> IMPACT_CANDIDATE -> POST_EVENT_VERIFY ->`
      `CONFIRMED/STATIC_CHANGE -> RECOVERY -> IDLE`.
- [ ] Add a 3-5 second evidence join buffer so impact, episode, and static-change
      evidence may arrive in either order.
- [ ] Treat placement, removal, and uprighting as static scene changes, not
      object-topple alarms.
- [ ] Preserve re-arming so repeated real events can be detected.

Acceptance gate:

- Hand wave reports activity only.
- Placement/removal/uprighting reports static scene change only.
- Topple requires impact context, multi-link support, and post-event stillness.
- Repeated topples can alarm after recovery; one node dropping out degrades
  confidence without freezing the system.

### Phase 3 - Deploy Honest Edge AI

Status: PENDING

Tasks:

- [ ] Collect independent sessions across positions, days, and disturbances.
- [ ] Split train/validation/holdout by complete capture session, never by
      overlapping windows.
- [ ] Start with defensible classes: empty, human motion, static object change,
      topple-like event, and occupied-still proxy. Do not claim full human
      activity recognition without corresponding human data.
- [ ] Compare a standardized linear model, small MLP, and compact 1D CNN using
      macro-F1, per-class recall, confusion matrices, and event latency.
- [ ] Export the selected model through the official ESP-DL flow to `.espdl`,
      integrate inference on ESP32-S3, and retain the rule state machine as a
      safety and explainability gate.
- [ ] Measure board latency, model size, memory usage, and independent holdout
      performance.

Acceptance gate:

- The firmware contains and invokes a versioned model artifact.
- Demo-class independent holdout macro-F1 is at least 0.85 and topple recall is
  at least 0.90, or the report clearly states the measured lower result.
- Every published metric is generated by a reproducible script or board log.

### Phase 4 - Final Validation and Presentation

Status: PENDING

Tasks:

- [ ] Separate raw link quality Q, fusion participation weight P, effective-node
      status, and classifier confidence in telemetry and the dashboard.
- [ ] Validate the final geometry and configurable port map.
- [ ] Run: 30-minute empty field; 20 hand waves; 20 placements/removals; 20
      topples; repeated re-arm; receiver dropout; and packet-rate variation.
- [ ] Record event-level precision, recall, false alarms per hour, and latency.
- [ ] Convert representative captures into replay fixtures and regression tests.

Acceptance gate:

- The live demo, replay, documentation, and firmware all use the same algorithm
  version and metric definitions.
- The final report distinguishes measured results, limitations, and future work.

## Current Priority

Phase 0 is complete. Phase 1A robust calibration and carrier-health software is
implemented and verified; the short three-receiver hardware smoke remains open.
After that smoke gate, write the Phase 1B implementation plan and begin with
failing packet-rate equivalence tests for the fixed-rate feature timeline.

## Phase 0 Inventory

- Inventory: `docs/handoffs/phase0-field-reconciliation-inventory.md`
- Source backup: `D:\WiFiSensing-backup\final-field-source-20260710.zip`
- Backup SHA-256:
  `9D9D3673F5784C7A00070C2446BBC73EBE5AF4CD47D28A2720B21CF69334C25E`

## Phase 0 Acceptance Evidence

- Python: `116/116` passed.
- Host CTest: `10/10` passed.
- Strict host CTest with `-Wall -Wextra -Werror -pedantic`: `10/10` passed.
- JavaScript: `node --check dashboard/static/app.js` passed.
- ESP-IDF 5.5.1 coordinator build passed; binary size `0xbf7f0` bytes.
- ESP-IDF 5.5.1 receiver-1 build passed; binary size `0xbe860` bytes.
- Receiver overlays are test-verified to differ only by node ID.
- Reconciliation commit: `d545dcc`.
- Remote branch: `origin/codex/algorithm-hardening`.

## Errors Encountered

| Error | Attempt | Resolution |
|---|---:|---|
| PowerShell rejected a `foreach` result piped directly into `Sort-Object` | 1 | Replaced the pipeline with an explicit result array. |
| Full recursive hash/diff scan timed out because build outputs were present | 2 | Switched to Git-tracked changes plus filtered relevant untracked files; generated outputs are excluded. |
| Directory junction still resolved to the Chinese source path during IDF Kconfig generation | 1 | Created a real detached ASCII Git worktree and applied the current firmware diff there. |
| First full coordinator and receiver IDF builds exceeded the 180-second tool wait | 2 | Verified artifacts/process exit, then ran an incremental build to obtain an explicit successful completion. |
| Requested review subagent could not start because its service usage limit was reached | 1 | Continued with local diff review, strict compiler checks, and complete automated tests. |
| Parallel PowerShell context read exceeded the wrapper timeout | 1 | Retried smaller UTF-8 non-login reads with independent timeouts. |
| MinGW could not regenerate Host dependency files from the Chinese repository path | 1 | Moved all Host CMake/CTest verification to a real detached ASCII Git worktree. |
| A Python test depended on an ignored private JSONL capture | 1 | Replaced the dependency with an equivalent inline capture-shaped fixture; clean worktrees now run the full suite. |
| Initial IDF command lacked the exported Ninja/tool PATH | 1 | Set `IDF_PYTHON_ENV_PATH` and invoked the official `export.ps1` before every build. |
| Parallel full IDF builds exceeded the 10-minute wrapper while Ninja children continued | 1 | Waited for both child processes, verified artifacts, then ran incremental builds to obtain explicit `Project build complete` exits. |

## Decision Log

- 2026-07-10: Adopted this phased plan after a full algorithm review.
- 2026-07-10: Chose source reconciliation before threshold or model work because
  the final-field repository and GitHub main contain divergent implementations.
- 2026-07-10: Defined edge-AI deployment as a board-invoked `.espdl` model with
  reproducible holdout and resource measurements.
- 2026-07-11: Completed the Phase 1A software gate with robust log-amplitude
  calibration, explicit carrier health gates, deterministic spectral selection,
  and backward-compatible calibration diagnostics. Hardware smoke remains a
  separate acceptance requirement.

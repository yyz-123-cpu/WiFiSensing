# Phase 0 Final-Field Reconciliation Inventory

Date: 2026-07-10

## Repository Snapshots

- GitHub integration repository: `D:\WiFi感知`
- Integration HEAD at inventory time: `3cb34cd99e87f6bb72fd089021dcb026a8703f78`
- Final-field repository: `D:\WiFiSensing`
- Final-field HEAD: `c65d40db4c43fb15ec0f5e91fdda04c48433cc3f`
- Final-field branch: `codex/phase-1-single-link-csi`
- The final-field repository was inspected read-only; its dirty working tree was
  not reset, stashed, staged, or modified.

Source-only backup:

- Archive: `D:\WiFiSensing-backup\final-field-source-20260710.zip`
- Entries: 169
- Size: 320321 bytes
- SHA-256: `9D9D3673F5784C7A00070C2446BBC73EBE5AF4CD47D28A2720B21CF69334C25E`
- Excluded: build directories, object files, executables, firmware binaries,
  Python caches, runtime logs, captures, and large deliverables.

## Important History Fact

The final-field HEAD is the earlier `c65d40d` commit. GitHub main contains the
later publication commit `3cb34cd`, which already copied a substantial subset of
the dirty final-field files. Migration must therefore compare file content and
must not replay every untracked file blindly.

## Already Present in GitHub Main

These final-field files are byte-identical to their current main counterparts and
do not need migration:

- Dashboard server and dashboard smoothness/demo reports.
- Event outcome implementation and tests.
- Radio transmit-gate header and host test.
- Host CMake registration for current tests.
- Dashboard server/static, replay, dataset, and edge-baseline Python tests except
  the files listed in the differing section below.
- Dataset, guided capture, baseline training, demo replay, and document tools
  except `tools/capture_serial.py`.
- Edge dataset specifications, pilot deployment plan, and coordinator baseboard
  design.

## Differing Files Requiring Review

### Batch A - Radio and Final-Field Configuration

- `firmware/components/radio_link/CMakeLists.txt`
- `firmware/components/radio_link/radio_link.c`
- `firmware/components/radio_link/radio_link_tx_gate.c`
- `firmware/main/Kconfig.projbuild`
- `firmware/sdkconfig.coordinator`
- `firmware/sdkconfig.defaults`
- `tests/python/test_firmware_config.py`

Purpose: preserve channel-1/final-field radio behavior and the tested transmit
gate without importing generated SDK configuration noise unnecessarily.

### Batch B - CSI Feature Stabilization

- `firmware/components/sensing_core/include/sensing_core.h`
- `firmware/components/sensing_core/sensing_core.c`
- `tests/host/test_sensing_core.c`

Purpose: migrate the final-field median filtering, residual reference, quiet
presence release, and static RSSI rebase as the starting point for Phase 1.

### Batch C - Scene Memory and Event Integration

- `firmware/components/local_change/include/local_change.h`
- `firmware/components/local_change/local_change.c`
- `firmware/main/app_main.c`
- `tests/host/test_local_change.c`
- `tools/capture_serial.py`
- `tests/python/test_capture_serial.py`

Purpose: separate static scene changes from topple-like events, carry signed
scene deltas, retain impact context, and preserve re-arming behavior.

### Batch D - Final Layout and Dashboard Semantics

- `dashboard/state.py`
- `dashboard/static/app.js`
- `dashboard/static/index.html`
- `dashboard/static/styles.css`
- `tests/python/test_dashboard_state.py`

Purpose: migrate the final topology and scene-memory presentation. Q/P semantic
cleanup remains a Phase 4 task and must not be implied complete by this copy.

### Batch E - Evidence and Handoff Documentation

- `docs/bringup/phase-1-hardware-checklist.md`
- `docs/handoffs/current-context.md`
- `docs/superpowers/plans/2026-06-12-phase-2a-multi-node-fusion.md`
- `docs/superpowers/plans/2026-06-20-continuous-local-change-recovery.md`
- `docs/bringup/phase3a-final-field-channel1-image-audit.md` (field only)
- `docs/superpowers/plans/2026-06-26-scene-memory-presence-split.md` (field only)
- `docs/superpowers/plans/2026-07-05-hyperframes-demo-and-layout.md` (field only)

Purpose: preserve measured final-field evidence, final port mapping, and design
decisions while reconciling stale statements against the new master plan.

## Deliberately Excluded

- `build*` directories and ESP-IDF/CMake outputs.
- `__pycache__`, `.pyc`, `.exe`, `.bin`, `.elf`, `.map`, `.o`, `.obj`, and `.a`.
- Dashboard runtime logs and fault-handler logs.
- Generated screenshots, videos, Word documents, and temporary Office files.
- Captures are not copied during source reconciliation. Their provenance will be
  inventoried separately before Phase 3 dataset work.

## Migration Order

1. Batch A: radio/configuration with its tests.
2. Batch B: feature stabilization with host tests.
3. Batch C: scene memory/event integration with host tests.
4. Batch D: dashboard layout/state with Python tests.
5. Batch E: evidence and handoff documents.
6. Correct README metrics and run the complete host/Python suite.

Each batch must be reviewed as a semantic diff. A byte-for-byte directory copy
is prohibited because main already contains newer publication and documentation
changes.

## Reconciliation Result

- Batches A-D were migrated and their source/test files now match the preserved
  final-field versions, except for reviewed non-behavioral improvements:
  `esp_now_send_info_t` uses the public ESP-IDF callback type, one ring index
  expression was simplified algebraically, and one block was re-indented.
- The final-field audit and scene-memory implementation plan were preserved.
- Differing older plans/checklists remain historical instead of overwriting the
  new master plan.
- The HyperFrames demo plan is unrelated to the algorithm baseline and remains
  preserved in the source backup rather than being added to the algorithm
  migration commit.
- Generated builds, logs, caches, captures, and deliverables were not imported.

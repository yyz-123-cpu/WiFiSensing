# Phase 3A Phase 2B Data Expansion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a clean Phase 2B-only dataset that can separate `hand_wave` from `object_topple` on independent captures before any ESP-DL deployment work starts.

**Architecture:** Keep the current feature pipeline unchanged: recorder -> JSONL capture -> `tools/edge_dataset.py` -> feature CSV -> `tools/train_edge_baseline.py`. Improve only data quality and label quality. Every split must happen at capture level, not window level, and `hand_wave` labels must stay tight around transient motion while `object_topple` labels must include the post-impact persistent-change segment.

**Tech Stack:** ESP32-S3 Phase 2B coordinator on COM3, upper-computer dashboard recorder, JSONL captures, Python 3.11, `tools/edge_dataset.py`, `tools/train_edge_baseline.py`.

---

### Task 1: Freeze Batch-1 Capture Policy

**Files:**
- Create: `captures/phase3a-phase2b-batch1-labels-20260616.jsonl`
- Create: `captures/phase3a-phase2b-expanded-labels-20260616.jsonl`
- Reference: `captures/phase3a-holdout-labels-20260616.jsonl`
- Reference: `docs/bringup/phase3a-holdout-baseline-report.md`

- [ ] **Step 1: Write the batch-1 label scaffold**

Use this exact split policy:

```json
{"capture":"phase3a-phase2b-empty-train-a-COM3-20260616.jsonl","label":"empty","start_device_ms":10000,"end_device_ms":22000,"split":"train","notes":"clean empty capture train A"}
{"capture":"phase3a-phase2b-empty-train-b-COM3-20260616.jsonl","label":"empty","start_device_ms":10000,"end_device_ms":22000,"split":"train","notes":"clean empty capture train B"}
{"capture":"phase3a-phase2b-empty-val-a-COM3-20260616.jsonl","label":"empty","start_device_ms":10000,"end_device_ms":22000,"split":"val","notes":"clean empty capture val A"}
{"capture":"phase3a-phase2b-empty-test-a-COM3-20260616.jsonl","label":"empty","start_device_ms":10000,"end_device_ms":22000,"split":"test","notes":"clean empty capture test A"}
{"capture":"phase3a-phase2b-hand-wave-train-a-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-train-b-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-train-c-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-train-d-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-train-e-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-train-f-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"train","notes":"three quick waves near bottle without contact"}
{"capture":"phase3a-phase2b-hand-wave-val-a-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"val","notes":"validation hand-wave capture"}
{"capture":"phase3a-phase2b-hand-wave-val-b-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"val","notes":"validation hand-wave capture"}
{"capture":"phase3a-phase2b-hand-wave-test-a-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"test","notes":"test hand-wave capture"}
{"capture":"phase3a-phase2b-hand-wave-test-b-COM3-20260616.jsonl","label":"hand_wave","start_device_ms":9500,"end_device_ms":15500,"split":"test","notes":"test hand-wave capture"}
{"capture":"phase3a-phase2b-object-topple-train-a-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-train-b-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-train-c-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-train-d-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-train-e-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-train-f-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"train","notes":"single topple followed by hands-away stillness"}
{"capture":"phase3a-phase2b-object-topple-val-a-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"val","notes":"validation object-topple capture"}
{"capture":"phase3a-phase2b-object-topple-val-b-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"val","notes":"validation object-topple capture"}
{"capture":"phase3a-phase2b-object-topple-test-a-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"test","notes":"test object-topple capture"}
{"capture":"phase3a-phase2b-object-topple-test-b-COM3-20260616.jsonl","label":"object_topple","start_device_ms":9500,"end_device_ms":19500,"split":"test","notes":"test object-topple capture"}
```

- [ ] **Step 2: Save the scaffold and do not change split membership later**

Run:

```powershell
Copy-Item captures\phase3a-phase2b-batch1-labels-20260616.jsonl captures\phase3a-phase2b-expanded-labels-20260616.jsonl
```

Expected: the expanded file starts identical to the batch-1 file, and later batches only append new captures instead of moving existing captures between `train`, `val`, and `test`.

- [ ] **Step 3: Freeze the label geometry**

Use this rule for every new capture:

```text
empty:          10000 ms -> 22000 ms
hand_wave:       9500 ms -> 15500 ms
object_topple:   9500 ms -> 19500 ms
```

Expected: `hand_wave` stays centered on transient motion, while `object_topple` explicitly includes the persistent-change tail that should distinguish it from waving.

### Task 2: Record Clean Empty Captures

**Files:**
- Create: `captures/phase3a-phase2b-empty-train-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-empty-train-b-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-empty-val-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-empty-test-a-COM3-20260616.jsonl`

- [ ] **Step 1: Use one fixed empty-scene protocol**

Protocol:

```text
1. Reset COM3 with bottle upright and all four boards in frozen scene.
2. Wait for dashboard phase to return to stable baseline.
3. Start recording.
4. Keep the table fully still for 22 to 24 seconds.
5. Stop recording.
```

Expected: every empty capture contains no hand entry, no bottle contact, and no cable movement.

- [ ] **Step 2: Record the four empty captures**

Run one capture at a time:

```powershell
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-empty-train-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-empty-train-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-empty-val-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-empty-test-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
```

Expected: four JSONL captures exist, each with roughly 22 to 24 seconds of serial-backed dashboard data.

### Task 3: Record Hand-Wave Captures

**Files:**
- Create: `captures/phase3a-phase2b-hand-wave-train-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-train-b-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-train-c-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-train-d-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-train-e-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-train-f-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-val-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-val-b-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-test-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-hand-wave-test-b-COM3-20260616.jsonl`

- [ ] **Step 1: Use one fixed hand-wave protocol**

Protocol:

```text
1. Reset COM3 with bottle upright.
2. Wait 10 seconds with no motion.
3. Enter from the usual operator side.
4. Wave near the bottle three times over about 2 to 3 seconds.
5. Do not touch the bottle.
6. Leave the scene and hold still for at least 8 seconds.
7. Stop recording around 20 to 22 seconds.
```

Expected: the capture contains a transient disturbance with no persistent bottle-state change.

- [ ] **Step 2: Record ten independent hand-wave captures**

Run one capture at a time:

```powershell
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-c-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-d-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-e-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-train-f-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-val-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-val-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-test-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-hand-wave-test-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
```

Expected: ten hand-wave captures exist, and no capture is reused across splits.

### Task 4: Record Object-Topple Captures

**Files:**
- Create: `captures/phase3a-phase2b-object-topple-train-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-train-b-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-train-c-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-train-d-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-train-e-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-train-f-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-val-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-val-b-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-test-a-COM3-20260616.jsonl`
- Create: `captures/phase3a-phase2b-object-topple-test-b-COM3-20260616.jsonl`

- [ ] **Step 1: Use one fixed object-topple protocol**

Protocol:

```text
1. Reset COM3 with bottle upright.
2. Wait 10 seconds with no motion.
3. Push the bottle down once.
4. Remove the hand immediately.
5. Keep the scene still for at least 8 to 10 seconds with the bottle remaining down.
6. Stop recording around 24 to 26 seconds.
```

Expected: the capture contains both the impact region and the persistent changed state afterward.

- [ ] **Step 2: Record ten independent object-topple captures**

Run one capture at a time:

```powershell
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-c-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-d-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-e-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-train-f-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-val-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-val-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-test-a-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
python -m dashboard.server --port COM3 --record captures/phase3a-phase2b-object-topple-test-b-COM3-20260616.jsonl --host 127.0.0.1 --port-http 8765
```

Expected: ten object-topple captures exist, and every capture ends with the bottle still down.

### Task 5: Build the Expanded Feature Table and Baseline Summary

**Files:**
- Create: `captures/phase3a-phase2b-expanded-features-20260616.csv`
- Create: `captures/phase3a-phase2b-expanded-baseline-summary-20260616.json`
- Create: `docs/bringup/phase3a-phase2b-expanded-baseline-report.md`

- [ ] **Step 1: Convert labels to feature windows**

Run:

```powershell
python tools\edge_dataset.py captures\phase3a-phase2b-expanded-labels-20260616.jsonl captures\phase3a-phase2b-expanded-features-20260616.csv
```

Expected: the CSV is generated successfully and contains only Phase 2B capture rows with no missing file references.

- [ ] **Step 2: Retrain the baseline on the expanded dataset**

Run:

```powershell
python tools\train_edge_baseline.py captures\phase3a-phase2b-expanded-features-20260616.csv captures\phase3a-phase2b-expanded-baseline-summary-20260616.json
```

Expected: the summary JSON reports `evaluation_mode` with `train`, `val`, and `test` rows coming from different captures.

- [ ] **Step 3: Write the result report**

Record these exact items in `docs/bringup/phase3a-phase2b-expanded-baseline-report.md`:

```text
1. Number of captures per class and split.
2. Number of windows per class and split.
3. Accuracy on val and test.
4. Confusion matrix.
5. Whether hand_wave recall and object_topple recall both improved over the 0.56 holdout baseline.
```

Expected: we can compare the new report directly against `docs/bringup/phase3a-holdout-baseline-report.md`.

### Task 6: Gate the Next Stage

**Files:**
- Modify: `docs/handoffs/current-context.md`

- [ ] **Step 1: Use an explicit promotion gate**

Promote this dataset to the ESP-DL preparation stage only if all of these are true:

```text
1. empty remains near-perfect on val and test;
2. hand_wave recall is at least 0.75 on holdout data;
3. object_topple recall is at least 0.75 on holdout data;
4. hand_wave is no longer fully collapsed into object_topple in the confusion matrix.
```

Expected: we do not start quantization or board-side inference with a dataset that still confuses the two dynamic classes.

- [ ] **Step 2: If the gate fails, add Batch-2 classes instead of tuning the model first**

Batch-2 priority:

```text
1. object_upright_static
2. occupied_still_proxy
3. slightly shifted bottle positions
4. slightly changed operator entry direction
```

Expected: the next gain comes from richer negative and near-boundary data, not from prematurely swapping classifiers.

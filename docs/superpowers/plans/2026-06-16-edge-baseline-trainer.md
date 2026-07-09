# Edge Baseline Trainer Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a small offline baseline trainer that reads Phase 3A feature CSV files, trains an honest first classifier, and writes an auditable confusion-matrix summary.

**Architecture:** Keep the first trainer dependency-light and transparent. A focused `tools/train_edge_baseline.py` module will load rows from the existing feature CSV, select numeric feature columns, train a nearest-centroid baseline, and emit a JSON summary with predictions and confusion counts. Missing telemetry stays blank and is ignored during distance calculation rather than being converted into fake zeros.

**Tech Stack:** Python 3.11+, standard library `csv/json/math/argparse`, Python `unittest`.

---

## File Structure

- Create: `tools/train_edge_baseline.py`
- Create: `tests/python/test_edge_baseline_trainer.py`
- Modify: `docs/handoffs/current-context.md`

### Task 1: Baseline Trainer Core

**Files:**
- Create: `tools/train_edge_baseline.py`
- Test: `tests/python/test_edge_baseline_trainer.py`

- [ ] **Step 1: Write the failing test**

```python
def test_trains_nearest_centroid_model_and_reports_confusion_matrix(self):
    rows = [
        {"label": "empty", "split": "train", "fusion_motion_mean": "0.10", "fusion_impact_max": "0.20"},
        {"label": "empty", "split": "train", "fusion_motion_mean": "0.11", "fusion_impact_max": "0.21"},
        {"label": "hand_wave", "split": "train", "fusion_motion_mean": "0.35", "fusion_impact_max": "0.80"},
        {"label": "hand_wave", "split": "train", "fusion_motion_mean": "0.37", "fusion_impact_max": "0.82"},
    ]

    model = train_centroid_model(rows, ["fusion_motion_mean", "fusion_impact_max"])
    summary = evaluate_model(model, rows, ["fusion_motion_mean", "fusion_impact_max"])

    self.assertEqual(summary["labels"], ["empty", "hand_wave"])
    self.assertEqual(summary["confusion"]["empty"]["empty"], 2)
    self.assertEqual(summary["confusion"]["hand_wave"]["hand_wave"], 2)
```

- [ ] **Step 2: Run test to verify it fails**

Run:

```powershell
python -m unittest tests.python.test_edge_baseline_trainer -v
```

Expected: import fails because `tools.train_edge_baseline` does not exist.

- [ ] **Step 3: Write minimal implementation**

Create functions:

```python
def load_feature_rows(path: Path) -> list[dict]: ...
def numeric_feature_names(rows: list[dict]) -> list[str]: ...
def train_centroid_model(rows: list[dict], feature_names: list[str]) -> dict: ...
def predict_row(model: dict, row: dict) -> str: ...
def evaluate_model(model: dict, rows: list[dict], feature_names: list[str]) -> dict: ...
```

Rules:
- ignore metadata columns like `label`, `split`, `capture`, and window timing;
- ignore blank numeric cells instead of coercing them to zero;
- compute Euclidean distance only over features present in both the centroid and the sample;
- raise a clear `ValueError` when a row has no usable feature values.

- [ ] **Step 4: Run test to verify it passes**

Run:

```powershell
python -m unittest tests.python.test_edge_baseline_trainer -v
```

Expected: PASS.

- [ ] **Step 5: Commit**

```powershell
git add tools/train_edge_baseline.py tests/python/test_edge_baseline_trainer.py
git commit -m "feat: add edge baseline trainer"
```

### Task 2: CLI Summary And Real CSV Evaluation

**Files:**
- Modify: `tools/train_edge_baseline.py`
- Test: `tests/python/test_edge_baseline_trainer.py`
- Modify: `docs/handoffs/current-context.md`

- [ ] **Step 1: Write the failing test**

```python
def test_cli_writes_json_summary_with_mode_accuracy_and_feature_count(self):
    result = main([str(feature_csv), str(summary_json)])
    self.assertEqual(result, 0)
    summary = json.loads(summary_json.read_text(encoding="utf-8"))
    self.assertEqual(summary["evaluation_mode"], "training_only")
    self.assertIn("accuracy", summary)
    self.assertGreater(summary["feature_count"], 0)
```

- [ ] **Step 2: Run test to verify it fails**

Run:

```powershell
python -m unittest tests.python.test_edge_baseline_trainer -v
```

Expected: FAIL because `main()` does not yet write the summary file.

- [ ] **Step 3: Write minimal implementation**

Add CLI:

```python
def main(argv=None) -> int: ...
```

Behavior:
- positional arg 1: input feature CSV;
- positional arg 2: output summary JSON;
- if any `val` or `test` rows exist, evaluate on them and set
  `evaluation_mode` to `holdout`;
- otherwise evaluate on train rows and set `evaluation_mode` to
  `training_only`;
- write labels, feature names, feature count, row counts, accuracy,
  confusion matrix, and per-row predictions.

- [ ] **Step 4: Run focused and full tests**

Run:

```powershell
python -m unittest tests.python.test_edge_baseline_trainer -v
python -m unittest discover tests/python -v
python -m tools.train_edge_baseline captures/phase3a-seed-features-20260616.csv captures/phase3a-seed-baseline-summary-20260616.json
```

Expected:
- trainer tests pass;
- full Python suite stays green;
- the command writes a real summary JSON without crashing.

- [ ] **Step 5: Update handoff and commit**

Append the generated summary path and evaluation mode to
`docs/handoffs/current-context.md`, then commit:

```powershell
git add tools/train_edge_baseline.py tests/python/test_edge_baseline_trainer.py docs/handoffs/current-context.md
git commit -m "feat: add offline edge baseline evaluation"
```

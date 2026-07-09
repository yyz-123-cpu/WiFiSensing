# Phase 3A Edge-Model Dataset Design

Date: 2026-06-16

## Goal

Prepare a repeatable dataset pipeline for a later ESP32-S3 edge classifier.
The existing rule/state-machine detector remains the demo authority. The model
is added as a second verifier once enough labeled evidence exists.

## Approach Options

### Option A: Raw CSI Neural Model

Train directly on raw CSI amplitude/phase sequences. This is academically
attractive, but it requires a larger dataset, careful antenna control, and a
heavier on-device preprocessing path. It is not the best one-month route.

### Option B: Compact Feature-Window Classifier

Use the 10 Hz `FUSION` stream that already contains fused motion, presence,
impact, and per-node responses. Convert labeled time ranges into fixed windows
and train on summary features such as mean, peak, standard deviation, range,
slope, node contrast, and link health. This is the recommended path because it
reuses verified firmware and dashboard evidence.

### Option C: Upper-Computer Or Cloud Classifier

Train and run the model on the Raspberry Pi or a cloud service. This can help
analysis, but it weakens the embedded-chip story. It should remain a debugging
tool, not the primary competition claim.

## Scope

Phase 3A includes:

- a label schema for existing dashboard JSONL captures;
- validation for label ranges, class names, and capture paths;
- extraction of fixed-size feature windows from `FUSION` records;
- CSV output suitable for offline training and confusion-matrix evaluation;
- a small command-line tool that can be used after each live collection.

Phase 3A does not include:

- claiming final accuracy, model size, or inference latency;
- deploying ESP-DL into firmware;
- replacing the existing explainable rule detector;
- labeling human falls as verified unless we collect real safe proxy data.

## Label Classes

The first dataset should use labels that match what the current scene can
truthfully collect:

| Label | Meaning |
| --- | --- |
| `empty` | stable upright baseline, no intentional motion |
| `hand_wave` | transient motion that should not alarm |
| `object_topple` | water-bottle toppling proxy |
| `object_upright_static` | bottle upright and still after reset |
| `occupied_still_proxy` | static occupancy proxy, for future sit/stand work |

Later public-facing labels can be mapped from these classes, but the training
dataset should keep the physical truth visible.

## Label Schema

Labels are JSONL records:

```json
{
  "capture": "captures/phase2b-demo.jsonl",
  "label": "hand_wave",
  "start_device_ms": 120000,
  "end_device_ms": 132000,
  "split": "train",
  "notes": "operator cued hand wave near bottle"
}
```

`capture`, `label`, `start_device_ms`, and `end_device_ms` are required.
`split` defaults to `train`. `start_device_ms` is inclusive and
`end_device_ms` is exclusive. A label must contain at least one `FUSION`
record after filtering.

## Feature Windows

Default window settings:

- window length: 4000 ms;
- stride: 1000 ms;
- minimum samples: 12 fusion records per window.

Each window produces one CSV row. Features include:

- global motion, presence, and impact statistics;
- node 1-3 motion, presence, impact, and weight statistics;
- node presence contrast and impact consensus;
- active/stale/offline/degraded ratios;
- sample count and window duration.

The feature names are stable so an on-device implementation can compute the
same values from a ring buffer before calling ESP-DL.

## Data Flow

```text
live or replay JSONL capture
        |
        v
operator label JSONL ranges
        |
        v
Phase 3A feature-window extractor
        |
        +---- validated label summary
        |
        `---- CSV feature table
                  |
                  v
          offline trainer / future ESP-DL export
```

## Testing

Automated tests cover:

- valid label parsing and default split behavior;
- invalid labels, ranges, and class names;
- normalized dashboard JSONL extraction;
- feature values for a deterministic synthetic capture;
- empty label windows rejected with a clear error;
- CSV header stability.

Acceptance for this phase is a passing test suite plus one generated feature
CSV from current captures. Model training starts only after this extractor is
stable.

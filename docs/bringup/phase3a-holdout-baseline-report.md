# Phase 3A Holdout Baseline Report

Date: 2026-06-16

## Inputs

- Labels: `captures/phase3a-holdout-labels-20260616.jsonl`
- Features: `captures/phase3a-holdout-features-20260616.csv`
- Summary: `captures/phase3a-holdout-baseline-summary-20260616.json`

## Evaluation Mode

- `training_only` seed sanity check already passed earlier and is not reported
  here as a meaningful metric.
- This report uses `holdout` evaluation with:
  - training windows: `29`
  - holdout windows: `25`
  - numeric features: `99`

## Result

- Holdout accuracy: `0.56`

Confusion matrix:

| Actual | empty | hand_wave | object_topple |
| --- | ---: | ---: | ---: |
| `empty` | 11 | 0 | 0 |
| `hand_wave` | 0 | 0 | 7 |
| `object_topple` | 0 | 4 | 3 |

## Interpretation

The current nearest-centroid baseline separates `empty` well, but it does not
yet separate `hand_wave` from `object_topple` reliably on independent captures.

The strongest observed error modes are:

1. Every holdout `hand_wave` window was predicted as `object_topple`.
2. Most holdout `object_topple` windows were predicted as `hand_wave`.

This means the present feature set already captures "stable empty" versus
"something dynamic happened", but it still lacks enough cross-capture
discrimination between transient hand motion and persistent bottle-topple
behavior.

## Next Step

Before any ESP-DL deployment work, improve the dataset rather than chasing
architecture changes:

1. add more independent `hand_wave` and `object_topple` captures;
2. prefer newer Phase 2B normalized captures with per-node telemetry;
3. add labels for `object_upright_static` and `occupied_still_proxy`;
4. then compare this nearest-centroid baseline with a slightly stronger
   offline model on the same holdout split.

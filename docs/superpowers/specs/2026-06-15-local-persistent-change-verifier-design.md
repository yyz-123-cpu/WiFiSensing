# Local Persistent Change Verifier Design

Date: 2026-06-15

## Goal

Detect a persistent environmental change that is strong on one healthy sensing
link but diluted by the three-node fused average. Keep the existing global
event and outcome paths unchanged, and reject transient hand motion that
returns to the calibrated scene.

The verifier reports explainable local evidence. A local persistent change is
not, by itself, proof that a person fell.

## Evidence

The design is based on two captures made without recalibrating or moving the
boards:

- Normal hand wave:
  `captures/phase2a-multinode-normal-wave-*-20260615-124851.jsonl`
- Bottle fall:
  `captures/phase2a-multinode-samecal-bottle-fall-*-20260615-125231.jsonl`

The normal hand wave produced strong transient motion and impact evidence, but
no node exceeded `presence=0.36` and all nodes recovered.

The bottle fall did not create a multi-node impact episode. Its fused motion
peaked at `0.19`, so the existing outcome verifier never started. However,
node 3 changed from approximately `presence=0.20` to `presence=1.00` and
remained there for more than 23 seconds while motion settled. The fused
presence remained near `0.49`, below the existing global `0.60` threshold.

## Chosen Approach

Add a separate coordinator-side `local_change` component. It observes the
latest per-node motion and presence values from `fusion_core` and runs in
parallel with the existing event episode, global outcome, and legacy fall
detector paths.

This is preferred over lowering global thresholds because a global threshold
change would increase false alarms from hand waves and ordinary multi-link
noise. It is also preferred over embedding the behavior in `event_outcome`,
because the global verifier and local verifier have different triggers,
evidence, and output meanings.

## Data Flow

1. `fusion_core_snapshot()` exposes `node_presence[3]` alongside the existing
   per-node motion and impact arrays.
2. While idle, `local_change` learns an independent fixed presence baseline
   for each healthy node during low fused motion, then freezes it after the
   initial window fills.
3. A node becomes a candidate when its presence remains substantially above
   its baseline for a short debounce period.
4. The verifier freezes all node baselines and observes the candidate for ten
   seconds.
5. A candidate becomes `LOCAL_PERSISTENT_CHANGE` only when:
   - the candidate node remains healthy;
   - its post-change presence remains high and substantially above baseline;
   - fused motion is low for most of the verification interval.
6. A transient candidate that recovers becomes `RECOVERED_OR_UNCHANGED`.
7. A persistent verdict locks baseline learning until coordinator reset, as
   the existing global fall-like outcome does.

## Initial Conservative Thresholds

The first implementation uses constants local to the new component:

| Parameter | Initial value |
| --- | ---: |
| Baseline initialization window | 50 samples |
| Minimum baseline samples per node | 20 |
| Candidate presence threshold | 0.60 |
| Candidate delta above baseline | 0.30 |
| Candidate debounce | 500 ms |
| Verification interval | 10 seconds |
| Low fused-motion threshold | 0.20 |
| Required healthy, persistent, and low-motion ratio | 0.80 |
| Maximum accepted sample interval | 250 ms |

These values separate the current same-calibration captures: hand-wave node
presence peaks below `0.36`, while the changed bottle-fall node remains at
`1.00`. They are starting values and must be validated with repeated captures
before being treated as competition-ready thresholds.

## State And Outputs

The component has two states:

- `IDLE`: learn per-node baselines and debounce candidates.
- `VERIFYING`: freeze baselines and evaluate one candidate node.

The coordinator emits:

```text
EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=...,node=...,device_ms=...,baseline_presence=...,baseline_samples=...
EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=...,node=...,device_ms=...,outcome=...,reason=...,duration_ms=...,baseline_presence=...,post_presence_avg=...,presence_delta=...,persistent_ratio=...,low_motion_ratio=...,healthy_ratio=...
```

The normal `FUSION` record gains local verifier state, active node, and latest
verdict fields. Existing fields and meanings remain backward compatible.

Possible outcomes:

- `LOCAL_PERSISTENT_CHANGE`
- `RECOVERED_OR_UNCHANGED`
- `INSUFFICIENT_EVIDENCE`

The changed node is retained in the result so the future visualization can
highlight the affected link or region.

## Safety And Failure Handling

- Only nodes with recent evidence no older than 250 ms and fusion quality
  weight at least 0.50 contribute to baseline learning or verification.
- Long sample gaps do not count as healthy, persistent, or low-motion
  evidence.
- A candidate without a ready baseline reports insufficient evidence.
- Baselines do not learn during high motion, candidate debounce, verification,
  after their initialization window fills, or after a persistent verdict.
- Only one local candidate is verified at a time. When several nodes qualify
  together, choose the node with the largest presence delta.
- The local result is explainable evidence and must not be presented as a
  confirmed human fall without additional evidence.

## Test Strategy

Host tests must prove:

- transient high presence that recovers is rejected;
- a single healthy node with persistent high presence is detected;
- high post-change motion prevents a persistent verdict;
- poor node health and long sample gaps produce insufficient evidence;
- baselines freeze during verification and after a persistent verdict;
- simultaneous candidates select the largest node delta;
- time arithmetic remains correct across `uint32_t` wrap.

Fusion tests must prove per-node presence is exposed only for active nodes.
Parser tests must validate the two new event records and added fusion fields.

After host tests and a full ESP-IDF coordinator build pass, flash only COM3.
Run a same-layout normal-wave negative check followed by a bottle-fall
positive check. The acceptance target is no persistent local verdict for the
wave and one node-3 persistent local verdict for the bottle fall.

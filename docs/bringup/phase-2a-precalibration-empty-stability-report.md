# Phase 2A Pre-Calibration Empty-Scene Stability Report

Date: 2026-06-13

## Scope

This capture was intended to include a synchronized reset and fresh
calibration of all four boards. The capture process blocked the promised
operator start notification, so no reset action can be assumed. None of the
four logs contains a calibration record.

The evidence is therefore valid only as a 390-second empty-scene transport
stability capture using the existing, pre-placement calibration. It is not
valid evidence for the fresh-calibration empty-scene acceptance gate.

Evidence:

- `captures/phase2a-com3-five-minute-empty-20260613.jsonl`
- `captures/phase2a-com3-five-minute-empty-20260613.raw.log`
- `captures/phase2a-com4-node1-five-minute-empty-20260613.jsonl`
- `captures/phase2a-com4-node1-five-minute-empty-20260613.raw.log`
- `captures/phase2a-com5-node2-five-minute-empty-20260613.jsonl`
- `captures/phase2a-com5-node2-five-minute-empty-20260613.raw.log`
- `captures/phase2a-com8-node3-five-minute-empty-20260613.jsonl`
- `captures/phase2a-com8-node3-five-minute-empty-20260613.raw.log`

## Transport Results

| Check | Result |
| --- | --- |
| Capture duration | 390.0 seconds |
| Coordinator fusion output | 3901 reports, 10.00 Hz, maximum gap 108 ms |
| Receiver feature output | 3901 reports per receiver, 10.00 Hz, maximum gap 117 ms |
| Healthy three-node fusion | 3901/3901 reports had `active=3`, `stale=0`, `offline=0`, `degraded=0` |
| Coordinator transport errors | Send failures, ingress overflows, and decode errors remained zero |
| Coordinator rejected features | Increased once, from 7 to 8 |
| New receiver queue overflows | Zero; node counters remained fixed at 2, 3, and 3 |
| Calibration records | Zero on all four ports |
| Reset/crash signatures | None observed |

| Receiver | CSI PPS min / median / mean / max | Loss mean / max | Quality min |
| --- | --- | --- | --- |
| Node 1, COM4 | 68 / 95 / 93.99 / 101 | 0.0602 / 0.32 | 1.00 |
| Node 2, COM5 | 89 / 96 / 96.02 / 102 | 0.0399 / 0.11 | 1.00 |
| Node 3, COM8 | 87 / 95 / 94.67 / 100 | 0.0533 / 0.13 | 1.00 |

Node 1 had five one-second health windows below 80 CSI PPS. The lowest
four-window cluster was `69/72/68/68` PPS with maximum loss 0.32. It did not
cause a feature-stream gap or a stale-node report. Nodes 2 and 3 never fell
below 80 CSI PPS.

Transport stability gate: **PASS**

## Empty-Scene State-Machine Result

The empty-scene sensing result is unusable as an acceptance proof and would
fail the sensing gate if interpreted directly:

| State | Reports | Share |
| --- | ---: | ---: |
| `NORMAL` | 99 | 2.54% |
| `IMPACT_CANDIDATE` | 66 | 1.69% |
| `POST_IMPACT_VERIFY` | 685 | 17.56% |
| `FALL_SUSPECTED` | 3051 | 78.21% |

There were four observed `FALL_SUSPECTED` runs. The capture began while one
was already active. Three new runs began during the capture and lasted
approximately 3.5 seconds, 5.9 seconds, and 273.3 seconds.

The feature streams show a calibration mismatch consistent with moving the
boards into the final desktop scene without a fresh baseline:

- Node 1 and node 3 reported presence `1.0` for every feature.
- Fused presence remained at or above the detector threshold for every
  fusion report.
- Individual impact scores met the fusion threshold in 41.60% of node-1,
  29.35% of node-2, and 39.37% of node-3 feature reports.
- At least two nodes met the impact threshold in 1173/3901 fusion reports
  (30.07%).

Fresh-calibration empty-scene sensing gate: **NOT TESTED**

## Decision

Do not tune the fall detector from this capture. The old calibration is not
representative of the frozen desktop scene, and changing thresholds now would
hide a baseline-management problem.

The next physical gate is a separately coordinated reset capture:

1. Start all four serial captures in the background and confirm that they are
   recording.
2. Ask the operator to reset `COM3`, `COM4`, `COM5`, and `COM8`, one second
   apart.
3. Verify that all expected calibration records are present before starting a
   new five-minute empty-scene acceptance window.

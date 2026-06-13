# Phase 2A Controlled Bottle-Fall Diagnostic

Date: 2026-06-13

## Procedure

A 50-second four-port capture was started in the freshly calibrated frozen
desktop scene. After confirming all four streams were active, the host emitted
a 700 ms, 1200 Hz audio cue. The intended action was one central-area bottle
push-over followed by at least 20 seconds of no interaction.

The audio cue marker was:

- UTC: `2026-06-13T10:46:56.966Z`
- Local: `2026-06-13T18:46:56.966+08:00`
- Marker: `captures/phase2a-controlled-bottle-fall-cue-20260613-184652.json`

Because the operator did not explicitly send a completion label after the
cue, the cue-aligned signal is treated as a diagnostic event rather than a
formally labelled acceptance sample.

## Cue-Aligned Response

The strongest multi-node response occurred approximately 0.5 to 2.5 seconds
after the audio cue.

| Signal | Peak | Time after cue |
| --- | ---: | ---: |
| Fused impact | 0.62 | 1.11 s |
| Fused motion | 0.38 | 1.61 s |
| Node 1 impact | 0.99 | 1.00 s |
| Node 2 impact | 0.62 | 1.87 s |
| Node 3 impact | 0.88 | 3.88 s |

All three receivers clearly responded, demonstrating useful central-area
multi-node sensitivity. The cue-aligned high motion caused the state machine
to return from its pre-existing verification state to `NORMAL`. A subsequent
multi-node impact consensus at 1.91 seconds entered `IMPACT_CANDIDATE`, but
the continued high motion prevented it from entering post-impact
verification.

## State-Machine Observation

The capture began in `POST_IMPACT_VERIFY`, before the audio cue. This means
the pre-cue preparation or scene state had already triggered an impact
candidate, so the sample does not have a clean `NORMAL` precondition.

After the cue, several later low-motion impact candidates occurred. A
candidate at 16.51 seconds entered `POST_IMPACT_VERIFY` at 16.61 seconds and
matured into `FALL_SUSPECTED` at 26.61 seconds. The alarm therefore cannot be
cleanly attributed to the cue-aligned push-over; it was triggered by a later
impact-score recurrence while the bottle remained static.

| State | Reports |
| --- | ---: |
| `NORMAL` | 128 |
| `IMPACT_CANDIDATE` | 25 |
| `POST_IMPACT_VERIFY` | 151 |
| `FALL_SUSPECTED` | 197 |

Transport remained healthy: each stream produced 501 feature/fusion reports
and 50 health reports, receiver CSI PPS minima were 91/92/91, and no receiver
overflow occurred.

## Evidence

- `captures/phase2a-com3-controlled-bottle-fall-20260613-184652.jsonl`
- `captures/phase2a-com3-controlled-bottle-fall-20260613-184652.raw.log`
- `captures/phase2a-com4-node1-controlled-bottle-fall-20260613-184652.jsonl`
- `captures/phase2a-com4-node1-controlled-bottle-fall-20260613-184652.raw.log`
- `captures/phase2a-com5-node2-controlled-bottle-fall-20260613-184652.jsonl`
- `captures/phase2a-com5-node2-controlled-bottle-fall-20260613-184652.raw.log`
- `captures/phase2a-com8-node3-controlled-bottle-fall-20260613-184652.jsonl`
- `captures/phase2a-com8-node3-controlled-bottle-fall-20260613-184652.raw.log`

## Decision

Multi-node central-area sensitivity: **PASS**

Clean cue-to-fall temporal attribution: **FAIL**

Do not tune thresholds from this one sample. The next experiment must include
a clean `NORMAL` precondition and explicit operator completion. It should
separate:

1. a short hand-motion-only negative control with nothing left in the scene;
2. a bottle push-over positive sample after the bottle has been stationary
   long enough for the coordinator to be continuously `NORMAL`.

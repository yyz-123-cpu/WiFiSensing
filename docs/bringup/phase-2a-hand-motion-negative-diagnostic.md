# Phase 2A Audio-Cued Hand-Motion Negative Diagnostic

Date: 2026-06-13

## Procedure

The bottle was removed from the sensing scene. The coordinator was observed
until it had remained continuously `NORMAL` for approximately 9.8 seconds.
A 45-second four-port capture was then started. After confirming all streams
were active, the host emitted a 700 ms, 1200 Hz audio cue.

The requested negative-control action was one approximately two-second hand
wave above the central area without touching the table, boards, or cables.
The operator explicitly reported completion, but the completion message
arrived after the 45-second capture had ended. The audio cue remains the
primary alignment marker.

- Cue UTC: `2026-06-13T10:57:36.567Z`
- Cue local: `2026-06-13T18:57:36.567+08:00`
- Cue marker: `captures/phase2a-hand-motion-negative-cue-20260613-185732.json`
- Completion marker:
  `captures/phase2a-hand-motion-negative-complete-20260613-185834.json`

## Cue-Aligned Response

The requested hand motion produced a strong multi-node response approximately
1.8 to 2.6 seconds after the cue.

| Signal | Peak | Time after cue |
| --- | ---: | ---: |
| Fused motion | 0.32 | 2.01 s |
| Fused impact | 0.79 | 2.61 s |
| Node 1 motion / impact | 0.67 / 1.00 | 1.98 / 1.78 s |
| Node 2 motion / impact | 0.20 / 1.00 | 14.25 / 2.55 s |
| Node 3 motion / impact | 0.23 / 0.63 | 1.85 / 1.85 s |

The state machine did not emit `FALL_SUSPECTED`. However, the hand wave
generated multi-node impact consensus and repeatedly entered
`IMPACT_CANDIDATE` and `POST_IMPACT_VERIFY`.

| State | Reports |
| --- | ---: |
| `NORMAL` | 315 |
| `IMPACT_CANDIDATE` | 43 |
| `POST_IMPACT_VERIFY` | 93 |
| `FALL_SUSPECTED` | 0 |

The capture also contained short candidate/verification activity before the
audio cue, despite the preceding clean coordinator observation. This means
the sample is useful as a negative-control diagnostic but is not a perfectly
clean isolated event.

Transport remained healthy: each stream produced 451 feature/fusion reports
and 45 health reports, receiver CSI PPS minima were 87/94/91, and no receiver
overflow occurred.

## Evidence

- `captures/phase2a-com3-hand-motion-negative-20260613-185732.jsonl`
- `captures/phase2a-com3-hand-motion-negative-20260613-185732.raw.log`
- `captures/phase2a-com4-node1-hand-motion-negative-20260613-185732.jsonl`
- `captures/phase2a-com4-node1-hand-motion-negative-20260613-185732.raw.log`
- `captures/phase2a-com5-node2-hand-motion-negative-20260613-185732.jsonl`
- `captures/phase2a-com5-node2-hand-motion-negative-20260613-185732.raw.log`
- `captures/phase2a-com8-node3-hand-motion-negative-20260613-185732.jsonl`
- `captures/phase2a-com8-node3-hand-motion-negative-20260613-185732.raw.log`

## Decision

Hand-motion negative control, final fall alarm: **PASS**

Impact-event discrimination: **FAIL**

The bottle-fall diagnostic and this hand-motion diagnostic both produce high
multi-node impact scores, so threshold tuning cannot reliably separate them.
However, protocol v1 already gives the coordinator fused motion and impact
scores, per-node feature packets, node identity, and coordinator receive time.
The next software step is therefore a coordinator-side event episode tracker
that compares peak ordering, event duration, and per-node motion-to-impact
ratios before considering a protocol v2.

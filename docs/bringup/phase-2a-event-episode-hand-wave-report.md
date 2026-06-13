# Phase 2A Event Episode Hand-Wave Report

Date: 2026-06-13

## Procedure

A 35-second COM3 structured capture was started with the frozen four-board
desktop scene. After four seconds, the host emitted a 700 ms, 1200 Hz audio
cue. The requested action was one approximately two-second hand wave above the
central area without touching the table, boards, or cables. The operator
explicitly reported completion after the capture.

- Cue local time: `2026-06-13T21:04:49.4285016+08:00`
- Cue marker:
  `captures/phase2a-event-episode-hand-wave-cue-20260613-210444.json`

## Cue-Aligned Episode

Episode 90 started approximately 0.29 seconds before the audio cue and closed
4.72 seconds after the cue at the five-second maximum duration.

| Field | Value |
| --- | ---: |
| Verdict | `UNKNOWN` |
| Reason | `AMBIGUOUS_SHAPE` |
| Fused motion peak | 0.40 |
| Fused impact peak | 1.00 |
| Motion peak minus impact peak | +800 ms |
| Longest continuous motion | 3100 ms |
| Median node motion-to-impact ratio | 0.39 |
| Peak impact nodes | 3 |

The specified hand wave did not become `IMPACT_LIKE` and did not produce
`FALL_SUSPECTED`. It also did not become `SUSTAINED_MOTION`, because the impact
peak preceded the motion peak in this sample.

## Other Observations

- Fusion reports: 351
- All fusion reports had three active nodes with no stale, offline, or degraded
  state.
- No `FALL_SUSPECTED` report occurred.
- One `SUSTAINED_MOTION` episode completed about 29 seconds after the cue. It
  was not cue-aligned and cannot be attributed to the requested action.
- Coordinator health counters remained constant during the capture at five
  send failures and two rejected features; no ingress overflow or decode error
  occurred.

## Evidence

- `captures/phase2a-com3-event-episode-hand-wave-20260613-210444.jsonl`
- `captures/phase2a-com3-event-episode-hand-wave-20260613-210444.raw.log`
- `captures/phase2a-event-episode-hand-wave-cue-20260613-210444.json`

## Decision

- Hand-wave negative `IMPACT_LIKE` gate: **PASS**
- Hand-wave negative final-alarm gate: **PASS**
- Cue-aligned `SUSTAINED_MOTION` classification: **FAIL**
- Clean isolated attribution: **FAIL**

Do not tune from this single sample. The current conservative `UNKNOWN`
verdict is preferable to a false impact-like decision. Next collect a
cue-aligned bottle-fall sample and compare event-level motion duration, peak
ordering, and node motion-to-impact ratio.

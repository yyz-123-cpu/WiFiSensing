# Phase 2A Event Episode Bottle-Fall Report

Date: 2026-06-13

## Procedure

A 40-second COM3 structured capture was started with the frozen four-board
desktop scene. After approximately six seconds, the host emitted an audio cue.
The operator then tipped the water bottle over and explicitly reported
completion. The bottle remained down after the capture.

- Cue local time: `2026-06-13T21:12:05.4770984+08:00`
- Cue marker:
  `captures/phase2a-event-episode-bottle-fall-cue-20260613-211159.json`

## Cue-Aligned Episode

Episode 242 started approximately 2.46 seconds after the audio cue and closed
7.47 seconds after the cue at the five-second maximum duration.

| Field | Value |
| --- | ---: |
| Verdict | `SUSTAINED_MOTION` |
| Reason | `MOTION_PEAK_BEFORE_IMPACT` |
| Fused motion peak | 0.36 |
| Fused impact peak | 0.99 |
| Motion peak minus impact peak | -700 ms |
| Longest continuous motion | 2500 ms |
| Median node motion-to-impact ratio | 0.38 |
| Peak impact nodes | 3 |

This is an incorrect action-shape verdict. The bottle fall overlaps the
hand-wave sample in peak order, motion duration, and node ratio. Peak order
alone is therefore not a reliable semantic classifier.

## Post-Event Difference

The action outcome is strongly distinguishable from the hand-wave sample:

| Window Relative To Cue | Presence Average | Motion Average |
| --- | ---: | ---: |
| -4 to 0 seconds | 0.474 | 0.094 |
| +2 to +8 seconds | 0.829 | 0.211 |
| +10 to +20 seconds | 0.746 | 0.117 |
| +20 to +34 seconds | 0.831 | 0.093 |

During the +10 to +20 second settled window, 98% of fusion reports had motion
below 0.20 and 100% had presence at or above 0.60. The legacy fall detector
first reached `FALL_SUSPECTED` 16.865 seconds after the cue and remained there.

## Transport And Counts

- Fusion reports: 401
- Episode starts: 17
- Completed episodes: 17
- Completed `UNKNOWN`: 16
- Completed `SUSTAINED_MOTION`: 1
- Completed `IMPACT_LIKE`: 0
- `FALL_SUSPECTED` fusion reports: 179
- All fusion reports: `active=3`, `stale=0`, `offline=0`, `degraded=0`

## Evidence

- `captures/phase2a-com3-event-episode-bottle-fall-20260613-211159.jsonl`
- `captures/phase2a-com3-event-episode-bottle-fall-20260613-211159.raw.log`
- `captures/phase2a-event-episode-bottle-fall-cue-20260613-211159.json`

## Decision

- Multi-node transport during action: **PASS**
- Bottle-fall action-shape classification: **FAIL**
- Post-event persistent-change separability: **PASS**
- Legacy final fall-like outcome: **PASS**

Do not tune the peak-order classifier. Keep event episodes as explainable
evidence, remove semantic conclusions based only on peak order, and add a
second-stage outcome verifier using pre-event presence, post-event persistent
presence, low motion, and node health.

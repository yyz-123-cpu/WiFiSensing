# Phase 2A Event Episode Empty-Scene Smoke Report

Date: 2026-06-13

## Procedure

COM3 was flashed with coordinator image `ab5d399` while COM4, COM5, COM8 and
the frozen desktop scene remained unchanged. A 30-second COM3-only structured
capture was then recorded with no requested physical action.

## Transport

- Fusion reports: 301
- Coordinator health reports: 30
- All fusion reports: `active=3`, `stale=0`, `offline=0`, `degraded=0`
- Send failures, ingress overflows, decode errors and rejected features: 0
- Crash/assert signatures: none

## Episode Result

- Episode starts: 11
- Completed episodes: 10
- Completed `UNKNOWN`: 10
- Completed `SUSTAINED_MOTION`: 0
- Completed `IMPACT_LIKE`: 0
- Final `FALL_SUSPECTED`: 0

All starts were triggered by impact consensus. Nine episodes closed after
quiet and one closed at the five-second maximum duration. This confirms that
the structured event stream and conservative unknown verdict operate on real
hardware. It also shows that the existing impact score remains noisy in the
empty scene:

- fused impact average: 0.49
- fused impact maximum: 1.00
- 109 of 301 fusion reports had at least two impact nodes
- the legacy fall detector spent 131 reports in `POST_IMPACT_VERIFY`

## Evidence

- `captures/phase2a-com3-event-episode-empty-20260613-210051.jsonl`
- `captures/phase2a-com3-event-episode-empty-20260613-210051.raw.log`

## Decision

- Coordinator flash and three-node transport: **PASS**
- Structured event start/end records: **PASS**
- Empty-scene meaningful-verdict false-positive gate: **PASS**
- Empty-scene impact-candidate quietness: **FAIL**

Do not tune thresholds from this one short capture. Keep `UNKNOWN` episodes as
diagnostic evidence and hide them by default in the future competition
dashboard. Next collect audio-cued hand-motion and bottle-fall samples to
evaluate whether `SUSTAINED_MOTION` and `IMPACT_LIKE` provide useful separation.

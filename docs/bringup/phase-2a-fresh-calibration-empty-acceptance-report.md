# Phase 2A Fresh-Calibration Empty-Scene Acceptance Report

Date: 2026-06-13

## Setup

The frozen 60 cm by 50 cm desktop scene remained empty and fixed. Four
background serial captures were confirmed active before the operator reset
the boards in this order, approximately one second apart:

`COM3 -> COM4 -> COM5 -> COM8`

The reset and calibration capture ran for 240 seconds. A separate 330-second
empty-scene acceptance capture then ran without another reset or any requested
operator action.

## Fresh Calibration Evidence

| Port | Role | Result |
| --- | --- | --- |
| COM3 | Coordinator | Reset/boot captured; returned to healthy three-node `NORMAL` fusion |
| COM4 | Receiver node 1 | `ready`, 2914 frames, 97.13 CSI PPS, 0 overflows |
| COM5 | Receiver node 2 | `ready`, 2922 frames, 97.40 CSI PPS, 0 overflows |
| COM8 | Receiver node 3 | `ready`, 2889 frames, 96.30 CSI PPS, 0 overflows |

The post-calibration portion of the 240-second capture produced no
`FALL_SUSPECTED` report.

Calibration evidence:

- `captures/phase2a-com3-fresh-calibration-retry-20260613-121754.jsonl`
- `captures/phase2a-com3-fresh-calibration-retry-20260613-121754.raw.log`
- `captures/phase2a-com4-node1-fresh-calibration-retry-20260613-121754.jsonl`
- `captures/phase2a-com4-node1-fresh-calibration-retry-20260613-121754.raw.log`
- `captures/phase2a-com5-node2-fresh-calibration-retry-20260613-121754.jsonl`
- `captures/phase2a-com5-node2-fresh-calibration-retry-20260613-121754.raw.log`
- `captures/phase2a-com8-node3-fresh-calibration-retry-20260613-121754.jsonl`
- `captures/phase2a-com8-node3-fresh-calibration-retry-20260613-121754.raw.log`

Fresh calibration gate: **PASS**

## Empty-Scene Transport Results

| Check | Result |
| --- | --- |
| Acceptance duration | 330.0 seconds |
| Coordinator fusion output | 3301 reports, 10.00 Hz, maximum gap 112 ms |
| Receiver feature output | 3301 reports per receiver, 10.00 Hz |
| Healthy three-node fusion | 3301/3301 reports had `active=3`, `stale=0`, `offline=0`, `degraded=0` |
| Coordinator transport errors | Send failures, ingress overflows, and decode errors remained zero |
| Coordinator rejected features | Increased twice, from 1 to 3 |
| Receiver quality | Minimum 1.00 on all receivers |
| Receiver queue overflows | Zero throughout on all receivers |
| Reset/crash/watchdog signatures | None observed |

| Receiver | CSI PPS min / median / mean / max | Loss mean / max | Maximum feature gap |
| --- | --- | --- | --- |
| Node 1, COM4 | 86 / 96 / 95.57 / 102 | 0.0445 / 0.14 | 108 ms |
| Node 2, COM5 | 91 / 97 / 97.07 / 102 | 0.0295 / 0.09 | 107 ms |
| Node 3, COM8 | 87 / 96 / 95.64 / 102 | 0.0437 / 0.13 | 197 ms |

## Empty-Scene State-Machine Result

| State | Reports | Share |
| --- | ---: | ---: |
| `NORMAL` | 3279 | 99.33% |
| `IMPACT_CANDIDATE` | 13 | 0.39% |
| `POST_IMPACT_VERIFY` | 9 | 0.27% |
| `FALL_SUSPECTED` | 0 | 0.00% |

Three short impact-candidate runs occurred. Two expired without entering
verification. One entered `POST_IMPACT_VERIFY` for approximately 0.9 seconds
and returned to `NORMAL`. No empty-scene candidate matured into a false fall
alarm.

Acceptance evidence:

- `captures/phase2a-com3-fresh-empty-acceptance-20260613-122249.jsonl`
- `captures/phase2a-com3-fresh-empty-acceptance-20260613-122249.raw.log`
- `captures/phase2a-com4-node1-fresh-empty-acceptance-20260613-122249.jsonl`
- `captures/phase2a-com4-node1-fresh-empty-acceptance-20260613-122249.raw.log`
- `captures/phase2a-com5-node2-fresh-empty-acceptance-20260613-122249.jsonl`
- `captures/phase2a-com5-node2-fresh-empty-acceptance-20260613-122249.raw.log`
- `captures/phase2a-com8-node3-fresh-empty-acceptance-20260613-122249.jsonl`
- `captures/phase2a-com8-node3-fresh-empty-acceptance-20260613-122249.raw.log`

## Decision

Five-minute fresh-calibration empty-scene acceptance: **PASS**

The final desktop scene now has a verified fresh baseline and stable
three-node transport. The next sensing gate should use controlled, explicitly
timed actions without moving the boards or cables.

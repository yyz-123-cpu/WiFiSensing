# Phase 2A Three-Node Transport Smoke Report

Date: 2026-06-13

## Setup

| Port | Role | Node ID | Factory MAC | Flash action |
| --- | --- | ---: | --- | --- |
| COM3 | Coordinator | - | `dc:b4:d9:2b:dc:28` | Flashed `build-coordinator-dec9749` |
| COM4 | Receiver | 1 | `e0:72:a1:f3:bb:f4` | Retained verified receiver-node-1 image |
| COM5 | Receiver | 2 | `e0:72:a1:f4:ba:e8` | Flashed `build-receiver2-dec9749` |
| COM8 | Receiver | 3 | `e0:72:a1:f5:2e:bc` | Flashed `build-receiver3-dec9749` |

All three flash operations completed with image-hash verification and a hard
reset. The boards were not moved for the subsequent 90-second passive smoke
capture. No sensing action was requested from the operator during the capture.

Evidence:

- `captures/phase2a-com3-three-node-smoke-20260613.jsonl`
- `captures/phase2a-com3-three-node-smoke-20260613.raw.log`
- `captures/phase2a-com4-node1-smoke-20260613.jsonl`
- `captures/phase2a-com4-node1-smoke-20260613.raw.log`
- `captures/phase2a-com5-node2-smoke-20260613.jsonl`
- `captures/phase2a-com5-node2-smoke-20260613.raw.log`
- `captures/phase2a-com8-node3-smoke-20260613.jsonl`
- `captures/phase2a-com8-node3-smoke-20260613.raw.log`

## Transport Results

| Check | Result |
| --- | --- |
| Coordinator fusion output | 901 reports in 90 seconds, approximately 10.0 Hz |
| Node 1 feature output | 901 reports in 90 seconds, approximately 10.0 Hz |
| Node 2 feature output | 900 reports in 90 seconds, approximately 10.0 Hz |
| Node 3 feature output | 901 reports in 90 seconds, approximately 10.0 Hz |
| Healthy three-node fusion | 901/901 reports had `active=3`, `stale=0`, `offline=0`, `degraded=0` |
| Coordinator transport errors | All 90 health reports had zero send failures, ingress overflows, decode errors, and rejected features |
| Receiver queue overflows | Zero on all three receivers |
| Node 1 CSI PPS | Minimum 87, median 95, maximum 100 |
| Node 2 CSI PPS | Minimum 89, median 96, maximum 100 |
| Node 3 CSI PPS | Minimum 86, median 96, maximum 101 |
| Receiver quality | Minimum 1.00 on all three receivers |
| Reset/crash signatures | None observed |

## Passive State-Machine Observation

The passive, unprompted window produced three multi-node impact-candidate
runs. Two progressed to `POST_IMPACT_VERIFY`; no run reached
`FALL_SUSPECTED`.

| State | Report count |
| --- | ---: |
| `NORMAL` | 870 |
| `IMPACT_CANDIDATE` | 8 |
| `POST_IMPACT_VERIFY` | 23 |
| `FALL_SUSPECTED` | 0 |

The last candidate occurred near the end of the capture, so its eventual
return to `NORMAL` was not observed. These background candidates do not block
the transport smoke proof, but the five-minute empty-scene acceptance capture
must show that they do not mature into false `FALL_SUSPECTED` alarms.

## Decision

Three-node transport smoke proof: **PASS**

Stage C flashing is complete. Stage C remains incomplete until the final
desktop scene coordinates, region labels, and antenna orientations are frozen
and recorded before a fresh calibration.

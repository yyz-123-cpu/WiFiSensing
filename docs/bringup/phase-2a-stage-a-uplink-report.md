# Phase 2A Stage A Two-Board Feature-Uplink Report

Date: 2026-06-13

## Setup

- COM3: coordinator, factory MAC `dc:b4:d9:2b:dc:28`
- COM4: receiver node 1, factory MAC `e0:72:a1:f3:bb:f4`
- Both boards remained fixed and used their onboard PCB antennas.
- Passive structured capture duration: 75 seconds
- No operator action was requested during the capture.

Evidence:

- `captures/phase2a-com3-one-node-uplink-20260613.jsonl`
- `captures/phase2a-com3-one-node-uplink-20260613.raw.log`
- `captures/phase2a-com4-node1-uplink-20260613.jsonl`
- `captures/phase2a-com4-node1-uplink-20260613.raw.log`

## Results

| Check | Result |
| --- | --- |
| COM4 receiver identity | 751/751 feature reports and 75/75 health reports used `node=1` |
| COM4 feature rate | 751 reports in 75 seconds, approximately 10.0 Hz |
| COM3 fusion rate | 751 reports in 75 seconds, approximately 10.0 Hz |
| Expected one-node fusion mode | 751/751 reports had `active=1`, `stale=0`, `offline=2`, `degraded=1` |
| Fusion state | 751/751 reports remained `NORMAL` |
| Coordinator transport errors | Maximum send failures, ingress overflows, decode errors, and rejected features were all 0 |
| Receiver queue overflows | Maximum was 0 |
| Receiver CSI rate | Minimum 68 PPS, median 80 PPS, maximum 92 PPS |
| Receiver reported loss | Minimum 0.08, median 0.20, maximum 0.32 |
| Receiver quality | Minimum 1.00 |
| Reset/crash signatures | None observed |

The passive capture started after receiver calibration had already completed,
so it did not contain a `CALIBRATION,node=1,status=ready` line. Continuous
post-calibration feature output confirms the receiver was in its ready
operating state.

Eight fusion reports briefly contained `impact_nodes=1`, with a maximum impact
score of 0.45. The coordinator correctly remained in `NORMAL` because the
multi-node impact-consensus gate was not satisfied.

## Decision

Stage A two-board feature-uplink proof: **PASS**

The node-1 MAC binding, feature transport, bounded ingress path, and one-node
degraded fusion behavior are working on hardware. The CSI-rate minimum of
68 PPS is below the later Stage D per-receiver gate and must be re-evaluated
during the four-board five-minute transport test; it does not block Stage B.

Next: identify the two remaining boards one at a time, bind their factory MACs
to receiver node IDs 2 and 3, then rebuild the coordinator image.

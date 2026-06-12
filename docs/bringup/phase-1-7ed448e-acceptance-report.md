# Phase 1 Single-Link Acceptance Report

## Build Record

- Date: 2026-06-12
- Firmware commit: `7ed448ee5428d9924e59413ea57f77d103dbc080`
- Coordinator board: COM3, PCB antenna, factory MAC `dc:b4:d9:2b:dc:28`
- Receiver board: COM4, PCB antenna, factory MAC `e0:72:a1:f3:bb:f4`
- Fixed channel: 6
- Coordinator image:
  - Path: `C:\codex-wifi-idf-build\firmware\build-coordinator-7ed448e\wifi_sensing.bin`
  - Size: 768592 bytes
  - SHA-256: `DB82B98BAAFDDE1C92F162DD0DD2C5184E60995B3BD9C2250D68F1683FC4B83B`
- Receiver image:
  - Path: `C:\codex-wifi-idf-build\firmware\build-receiver-7ed448e\wifi_sensing.bin`
  - Size: 778480 bytes
  - SHA-256: `8C062F0BBDB320361B4AE49F39AD8B7E808618DBE350E3885623A2D279E46AB0`
- Generated configurations were checked to contain only their intended role.

## Verification Gates

- Host CTest ordinary build: 3/3 passed.
- Host CTest strict warning build: 3/3 passed.
- Python tests: 21/21 passed.
- Isolated ESP-IDF coordinator build: passed.
- Isolated ESP-IDF receiver build: passed.
- Independent review of the 300 ms occupancy confirmation change: no blocking findings.

## Occupancy Algorithm

The final single-link occupancy algorithm keeps the 1.5 dB enter threshold,
0.75 dB exit threshold, and slow empty-scene reference tracking. Continuous
confirmation was shortened from 500 ms to 300 ms. The maximum allowed frame
gap while accumulating a candidate was reduced to 100 ms so a CSI outage
cannot incorrectly satisfy the confirmation timer.

Boundary tests prove:

- 290 ms of continuous evidence does not enter occupancy;
- 300 ms of continuous evidence enters occupancy;
- a 350 ms frame gap resets the candidate;
- slow empty-scene RSSI drift does not enter occupancy.

## Final Prompted Occupancy Validation

- Receiver capture: `captures/7ed448e-final-300ms-prompted-occupancy-com4.jsonl`
- Receiver raw log: `captures/7ed448e-final-300ms-prompted-occupancy-com4.log`
- Action markers: `captures/7ed448e-final-300ms-prompted-occupancy-markers.jsonl`
- Result: all 3 entries and all 3 exits recognized.
- Stable interval accuracy: 100% for every occupied and empty interval.
- Entry delays from prompt marker: 1.331-1.682 s.
- Exit delays from prompt marker: 1.454-1.511 s.
- Average receiver CSI rate: 92.26 PPS.
- Minimum one-second receiver CSI rate: 81 PPS.
- Queue overflow increase: 0.
- Empty false occupancy after the action sequence: 0.

Prompt-marker delay includes operator reaction and object movement time; it is
not a pure algorithm latency measurement.

## Five-Minute Link Acceptance

- Coordinator JSONL: `captures/7ed448e-final-acceptance-com3.jsonl`
- Coordinator raw log: `captures/7ed448e-final-acceptance-com3.log`
- Receiver JSONL: `captures/7ed448e-final-acceptance-com4.jsonl`
- Receiver raw log: `captures/7ed448e-final-acceptance-com4.log`
- Successful calibration:
  - status: ready
  - frames: 2711
  - CSI rate: 90.37 PPS
  - overflows: 0
- Post-calibration evidence duration: 360.99 s.

| Metric | Requirement | Measured | Result |
| --- | --- | --- | --- |
| Average coordinator TX attempt rate | 95-105 PPS | 100 PPS | PASS |
| Coordinator synchronous send failures | always 0 | 0 | PASS |
| Average receiver CSI rate after calibration | at least 80 PPS | 92.35 PPS | PASS |
| Receiver quality after calibration | average at least 0.80 | 0.997 | PASS |
| Receiver loss after calibration | average at most 0.20 | 0.0765 | PASS |
| Queue overflow increase | 0 | 0 | PASS |
| Unexpected restart/crash signatures | 0 | 0 | PASS |
| Calibration result | ready after valid 30 s interval | ready | PASS |
| Fresh feature output | 8-12 lines/s | 10.0 lines/s | PASS |

One 9.7 s occupied segment occurred immediately after calibration during the
manual-reset transition. It recovered automatically. The final complete
300-second empty interval contained zero occupied samples. Add a startup
suppression or reference-settling rule before the final demonstration build.

## Current Decision

Five-minute single-link acceptance: **PASS**

Phase 1 single-link engineering foundation: **COMPLETE**

Phase 1 repeatable impact target: **FAIL**

The failed impact target is a recorded algorithm limitation and a required
input to the next multi-node suspected-fall phase. It does not invalidate the
completed single-link transport, calibration, occupancy, health, and failure
handling foundation, but it means the formal Phase 1 completion gate remains
open.

## Repeatable Impact Experiments

### Finger Taps

- Receiver capture: `captures/7ed448e-final-prompted-impact20-com4.jsonl`
- Action markers: `captures/7ed448e-final-prompted-impact20-markers.jsonl`
- Average receiver CSI rate: 93.24 PPS.
- Queue overflow increase: 0.
- Empty baseline impact maximum: 0.33.
- Prompted tap impact range: 0.21-0.34.
- Result: **FAIL**. Finger taps were not distinguishable from empty-scene
  variation. This is consistent with the spatial-residual impact feature
  suppressing common-mode table vibration.

### Bottle Tips

- Receiver capture: `captures/7ed448e-final-prompted-bottle-tip20-com4.jsonl`
- Action markers: `captures/7ed448e-final-prompted-bottle-tip20-markers.jsonl`
- Average receiver CSI rate: 95.61 PPS.
- Queue overflow increase: 0.
- Bottle-tip impact range: 0.28-0.65.
- Bottle-prepare impact range: 0.27-1.00.
- At an impact threshold of 0.4, tips triggered 17/20 but normal bottle
  preparation also triggered 16/20.
- Result: **FAIL**. The single-link feature cannot reliably distinguish a
  bottle tip from the normal preparation/recovery action.

Do not lower the impact threshold to force a pass. Reliable suspected-fall
detection remains a multi-stage and multi-node task: spatially consistent
impact evidence, followed by a stable occupied region and abnormal stillness.
Use a mechanical action fixture for the final repeatability study.

## Coordinator Power-Off Check

- Coordinator capture: `captures/7ed448e-final-poweroff-com3.jsonl`
- Coordinator raw log: `captures/7ed448e-final-poweroff-com3.log`
- Receiver capture: `captures/7ed448e-final-poweroff-com4.jsonl`
- Receiver raw log: `captures/7ed448e-final-poweroff-com4.log`
- Pre-power-off average receiver CSI rate: 94.81 PPS.
- First zero-CSI health record occurred 0.999 s after the last nonzero health
  record.
- Receiver reported zero CSI, loss 1.0, quality 0.0, and overflows 0 for 24 s.
- Feature records after the first zero-CSI health record: 0.
- Unexpected receiver restart/crash signatures: 0.
- Result: **PASS**.

## Phase 1 Decision

Formal Phase 1 acceptance: **FAIL**

Proceed with multi-receiver enabling work to resolve the open impact gate.
Preserve the single-link baseline and do not tune impact thresholds lower. The
next implementation must use multiple receiver nodes, a staged
impact-then-stillness decision, and repeatable mechanical actions to address
the recorded impact limitation. Re-run the formal Phase 1 completion gate
after impact discrimination is demonstrated.

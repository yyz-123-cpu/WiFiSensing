# Phase 2A Local Persistent Change Hardware Report

Date: 2026-06-15

## Scene

- Desktop scene: approximately 60 cm by 50 cm
- COM3: coordinator, top
- COM4 / node 1: bottom
- COM5 / node 2: right
- COM8 / node 3: left
- Antennas: onboard PCB antennas

The three receivers were recalibrated with the bottle upright. Node 1
continued to show strong RSSI drift and saturated presence, while nodes 2 and
3 stabilized near `0.20-0.22`. The final coordinator firmware therefore
excluded node 1 from local-change candidate selection because its baseline
was above the usable-dynamic-range gate.

## Final Acceptance

### Upright Static Negative

Evidence:
`captures/phase2a-local-gated-upright-final-COM3-20260615-190316.jsonl`

- Fusion samples: 251
- Active nodes: 3/3 for all samples
- Local verifying samples: 0
- `LOCAL_CHANGE_START`: 0
- `LOCAL_CHANGE_END`: 0

Result: **PASS**. The high-baseline node no longer caused a static false
persistent-change verdict.

### Hand-Wave Negative

Evidence:
`captures/phase2a-local-gated-wave-final-COM3-20260615-190508.jsonl`

- Fusion samples: 250
- Motion peak: `0.36`
- Impact peak: `0.70`
- Presence range: `0.45-1.00`
- Local verifying samples: 0
- Local-change events: 0

Result: **PASS**. The fusion layer observed the hand wave, but the local
persistent-change verifier did not classify it as an object-state change.

### Bottle-Fall Positive

Evidence:
`captures/phase2a-local-gated-bottle-final-COM3-20260615-190614.jsonl`

- Fusion samples: 281
- Active nodes: 3/3 for all samples
- Motion peak: `0.35`
- Impact peak: `0.80`
- Local verifier selected stable node 2
- Frozen node-2 baseline: `0.21`, 50 samples
- Verified post-change presence average: `1.00`
- Presence delta: `0.79`
- Persistent ratio: `0.99`
- Low-motion ratio: `0.83`
- Healthy ratio: `0.99`
- Verification duration: `10000 ms`
- Final local verdict: `LOCAL_PERSISTENT_CHANGE`
- Final local reason: `PERSISTENT_NODE_CHANGE_AND_STILLNESS`
- Global outcome: `FALL_LIKE_OUTCOME`
- Global reason: `PERSISTENT_CHANGE_AND_STILLNESS`

The first node-2 verification ended as `RECOVERED_OR_UNCHANGED` because its
low-motion ratio was only `0.66`. A second verification started after the
scene settled and passed all evidence ratios. This is expected behavior:
the verifier waits for persistent change plus stillness instead of treating
the initial motion alone as proof.

Result: **PASS**.

## Phase Result

The local persistent-change acceptance gate is complete:

1. Upright static scene does not produce a local-change false positive.
2. A normal hand wave produces dynamic evidence but no local-change verdict.
3. A bottle pushed over and left down produces an explainable, node-localized,
   ten-second persistent-change verdict.

Known limitation: node 1 is currently unsuitable for positive local-change
evidence in this physical layout because its presence baseline is saturated.
The system remains functional using stable nodes 2 and 3.

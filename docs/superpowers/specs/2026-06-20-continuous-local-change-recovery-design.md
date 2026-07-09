# Continuous Local Change Recovery Design

Date: 2026-06-20

## Context

The current local persistent change verifier suppresses all future local-change detection after one confirmed `LOCAL_PERSISTENT_CHANGE` by setting `baseline_locked=true`. This is acceptable as a short demo anti-spam guard, but it is not acceptable for a real room deployment because the system must detect repeated events over time without rebooting the coordinator.

## External References

- ESPectre uses an edge-driven `IDLE <-> MOTION` runtime policy with separate consecutive-hit filters for entering and leaving motion.
- Espressif `esp-csi/esp-radar` models Wi-Fi sensing as an FSM with active, inactive, and debounce states.
- Espressif `esp_wifi_sensing` exposes explicit static training, reset-baseline
  control, multi-channel FSM parameters, and ACTIVE/INACTIVE debounce windows.
  The key pattern for this project is to separate baseline training/rebasing
  from event confirmation instead of treating every persistent static change as
  the same semantic event.

The useful pattern for this project is not to copy those algorithms directly, but to adopt their event lifecycle: enter alarm with confirmation, leave alarm with recovery confirmation, and re-arm automatically.

## Target Behavior

1. In normal operation, the verifier remains in `IDLE` and watches the per-node calibrated presence/motion/health features.
2. When one node shows a stable local presence increase, the verifier enters `VERIFYING` and emits `LOCAL_CHANGE_START`.
3. If the change remains persistent and low-motion for the verify window, the verifier emits `LOCAL_CHANGE_END outcome=LOCAL_PERSISTENT_CHANGE` and enters a confirmed/hold state.
4. While the object or scene is still changed, the verifier does not emit duplicate alarms for the same held state.
5. When the active node returns near its pre-event baseline and remains low-motion/healthy for a recovery debounce window, the verifier emits `LOCAL_CHANGE_END outcome=RECOVERED_OR_UNCHANGED` for the same node.
6. At recovery completion, the verifier rebases every currently active low-motion
   node to the current static scene before returning to `IDLE`. This prevents a
   shifted upright bottle, minor repositioning, or restored scene from being
   immediately detected as a new object-topple event.
7. After recovery, the verifier can detect a later topple or persistent local change again.

## Proposed State Machine

```text
IDLE
  -> VERIFYING             candidate is stable for candidate debounce

VERIFYING
  -> CONFIRMED_HOLD        persistent local change confirmed
  -> IDLE                  recovered/insufficient evidence/poor health

CONFIRMED_HOLD
  -> RECOVERY_DEBOUNCE     active node returns near baseline

RECOVERY_DEBOUNCE
  -> IDLE                  recovery remains stable for recovery window
  -> CONFIRMED_HOLD        changed state returns before recovery completes
```

## Initial Threshold Policy

- Keep the existing 10 s persistent-change verification window for `LOCAL_PERSISTENT_CHANGE`.
- Add a short recovery debounce window, initially 3-5 s.
- Recovery should require:
  - the same active node is healthy;
  - motion is below the low-motion threshold;
  - presence is close to the frozen pre-event baseline;
  - the above stays true for most of the recovery window.
- The confirmed hold state prevents repeated alarms while the scene remains changed.

## Test-First Acceptance

Add a host test before changing production code:

1. Acquire quiet baseline.
2. Feed a persistent local change and expect one `LOCAL_PERSISTENT_CHANGE`.
3. Continue feeding the same changed state and expect no duplicate start/end alarm.
4. Feed recovered quiet samples and expect `RECOVERED_OR_UNCHANGED`.
5. Feed a second persistent local change and expect a new `LOCAL_CHANGE_START` and later a new `LOCAL_PERSISTENT_CHANGE`.

## Hardware Impact

Only the coordinator/master firmware owns the local-change verifier. Receivers do not need to be reflashed for this state-machine change unless feature extraction changes later.

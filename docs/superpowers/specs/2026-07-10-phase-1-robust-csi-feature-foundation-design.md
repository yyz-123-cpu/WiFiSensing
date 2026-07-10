# Phase 1 Robust CSI Feature Foundation Design

## Status

- Design approved in conversation on 2026-07-10.
- Production implementation has not started.
- Stability is the primary objective. Up to 100-150 ms of additional response
  latency is acceptable when it materially reduces false activity.

## Purpose

Stabilize the per-receiver CSI feature pipeline before changing three-link event
semantics or training an edge model. Phase 1 must make the same physical scene
produce comparable features across packet-rate changes, common RF gain shifts,
and slow environmental drift.

This phase fixes the feature foundation only. It does not redefine placement,
removal, topple, fall-like, or recovery decisions; those belong to Phase 2.

## Evidence Basis

The design follows two external findings rather than relying on threshold-only
tuning:

- Espressif's ESP-CSI radar example performs an explicit empty-room
  calibration, notes that longer calibration reduces false touches, exposes RF
  noise floor and RSSI, and uses consecutive threshold hits to reject isolated
  outliers.
- Published CSI preprocessing work shows that preprocessing choices materially
  affect sensing performance and must be evaluated as part of the sensing
  pipeline, not treated as cosmetic cleanup.

Primary references:

- https://github.com/espressif/esp-csi
- https://github.com/espressif/esp-csi/blob/master/examples/esp-radar/console_test/README.md
- https://arxiv.org/abs/2307.12126

## Current Failure Mechanisms

The current implementation has five specific weaknesses:

1. `SENSING_CALIBRATION_STDDEV_FLOOR` is `0.001f`, far below the effective
   quantization of integer I/Q amplitudes. A one-count change can therefore
   become an extreme z-score.
2. Carrier ranking minimizes coefficient of variation. This can select a dead
   or nearly constant carrier merely because it is stable.
3. Windows contain 30 and 100 frames. Their physical duration doubles when the
   packet rate falls from 100 PPS to 50 PPS.
4. Common RF gain changes are estimated after per-carrier standardization. If
   carrier scales differ, a physically common multiplicative change no longer
   appears common in standardized space.
5. `noise_floor` is captured but does not contribute to quality. Lifetime valid
   frame ratio also cannot describe a recent degraded link.

These faults can explain a link remaining high after an object is removed,
different links reacting to the same global disturbance, and sensitivity that
changes after a packet-rate change.

## Goals

- Robust empty-field center and scale for each eligible CSI carrier.
- Automatic rejection of dead, saturated, and persistently noisy carriers.
- Carrier selection that combines health, spectral spacing, and an optional
  evidence-generated task-usefulness profile.
- Feature timing with equivalent semantics from 50 to 100 PPS.
- Removal of frame-level common gain while retaining it as an auxiliary
  diagnostic.
- Slow quiet-reference adaptation that cannot learn through an active event.
- Recent packet, SNR, and carrier-health factors in link quality.
- Deterministic behavior and bounded memory suitable for ESP32-S3.

## Non-Goals

- No new event state machine or three-link voting rule.
- No class-specific edge model and no `.espdl` deployment.
- No claim that RSSI alone detects occupancy or object state.
- No dynamic Wi-Fi channel hopping. CSI transmitter and receivers remain on the
  configured common channel.
- No phase-based classification claim. Raw phase remains diagnostic until a
  separately validated sanitization method exists.

## Data Flow

```text
raw CSI frame
  -> frame validation and recent transport statistics
  -> log-amplitude conversion
  -> robust calibrated center/scale
  -> common log-gain estimate and subtraction
  -> per-carrier local residuals
  -> existing three-sample spatial median
  -> 50 ms feature bucket
  -> 300 ms fast / 1 s medium time windows
  -> motion, presence, impact, diagnostics, and quality
  -> existing receiver telemetry and Phase 2 fusion
```

## 1. Robust Calibration

### Representation

For carrier `k`, convert amplitude to:

```text
x[k] = log1p(sqrt(I[k]^2 + Q[k]^2))
```

The calibrator must use bounded deterministic storage. The preferred
implementation is a fixed log-amplitude histogram per carrier plus explicit
zero-IQ and saturation counters. The total additional calibration state must
remain below 32 KiB. No heap allocation occurs in the per-frame path.

### Center and scale

For each carrier:

```text
center[k] = median(x[k])
robust_scale[k] = max(1.4826 * MAD,
                      IQR / 1.349,
                      quantization_floor(center[k]))
```

The quantization floor is derived from a one-amplitude-count change around the
carrier center in log space. It is not a tiny arbitrary epsilon. This keeps a
one-count input change finite and moderate even when calibration samples are
otherwise identical.

Calibration remains invalid unless it has the configured duration, minimum PPS,
and at least 12 healthy candidates. Invalid calibration restarts; it never
silently falls back to the current `0.001f` scale.

### Carrier health gates

A candidate is rejected when any of the following is true:

- its zero-IQ or near-zero-energy ratio marks it as dead;
- its I/Q saturation ratio exceeds the configured health limit;
- its robust relative scale is a gross cohort outlier;
- it is absent from any accepted calibration frame;
- it belongs to an invalid CSI range for the current frame layout.

Noise rejection should use a cohort-robust boundary such as cohort median plus
three cohort MADs, with a documented absolute safety bound. This avoids tuning a
different unexplained variance threshold for every field setup.

### Selection

Healthy candidates are divided across the usable carrier index range. Selection
first chooses the best candidate in each spectral region, then fills empty
regions from the global ranking while preserving minimum index spacing.

Ranking order is:

1. valid task-usefulness score, when a matching profile exists;
2. health and robust stability;
3. spectral spacing;
4. carrier index as the deterministic tie breaker.

The usefulness profile is generated offline from complete labeled capture
sessions. It uses a robust between-class effect divided by pooled robust scale
and includes a CSI-layout fingerprint. A profile with the wrong CSI length,
channel/configuration fingerprint, or version is ignored. Without a profile,
all carriers receive neutral usefulness and selection remains health based.

## 2. Common-Gain Normalization

Common gain is estimated before dividing by carrier-specific scale:

```text
u[k] = x[k] - quiet_center[k]
gain = median(u[k])
z_local[k] = (u[k] - gain) / robust_scale[k]
```

Motion and spatial-presence features use `z_local`. The common `gain` is kept as
a bounded, low-weight diagnostic and must not independently raise presence or
impact. This preserves local spectral deformation while suppressing AGC and
shared RF-level shifts.

The existing three-frame median filter remains after spatial residual
calculation.

## 3. Fixed-Rate Feature Timeline

Raw CSI frames are accumulated into 50 ms buckets, producing a 20 Hz feature
timeline:

- robust/filtered center values represent motion and presence;
- within-bucket maxima preserve short impact evidence;
- packet count, sequence gaps, RSSI, and noise floor update quality;
- empty buckets do not inject zero-valued sensing samples.

Feature windows become time-defined:

- fast window: 300 ms;
- medium window: 1 s;
- quiet qualification: at least 3 s;
- stale/gap handling: a gap over 250 ms resets derivative history and lowers
  quality rather than creating a synthetic impact.

Unsigned timestamp differences are used so normal 32-bit microsecond timestamp
wrap does not break elapsed-time comparisons. Derivative-based diagnostics must
use elapsed time, not frame number.

At most one 50 ms bucket of new waiting is introduced. Together with the
existing spatial median, added feature latency must remain below 150 ms.

## 4. Slow Quiet Reference

Initial calibration remains immutable evidence. A separate `quiet_center` starts
from the calibrated center and may adapt slowly.

The reference may update only after all of these remain true for at least 3 s:

- motion is below the quiet bound;
- impact is below the quiet bound;
- no occupancy transition is being debounced;
- recent link quality is acceptable;
- no frame gap or saturation fault is active.

Reference updates use elapsed-time EMA behavior with an initial time constant of
60 s. Scale is not expanded during adaptation. Any motion, impact, occupancy
candidate, quality failure, or time gap immediately freezes adaptation and
restarts quiet qualification.

Static scene/event memory remains owned by the existing coordinator logic. The
slow reference reduces environmental drift; it must not emit placement,
removal, or topple outcomes and must not clear coordinator event state.

## 5. Link Quality

Quality is computed from a recent rolling interval, not lifetime totals. It uses:

- valid packet rate over elapsed time;
- sequence-gap loss rate;
- freshness/staleness;
- selected-carrier health ratio;
- SNR when both RSSI and noise floor are valid;
- frame validity and queue-overflow evidence already available at runtime.

An unavailable noise floor is marked unavailable and contributes a neutral
factor; it is never interpreted as a real 0 dBm floor. SNR affects
`quality_score`, not `presence_score`. Existing telemetry fields remain the
wire-level contract in Phase 1 unless a versioned payload migration is required.

## Implementation Slices

### Phase 1A - Robust calibration and carrier health

- Add failing host tests for robust center/scale and health gates.
- Replace mean/stddev calibration scaling.
- Add health-based, spectrally distributed selection.
- Keep the current runtime feature windows unchanged in this slice.

### Phase 1B - Time normalization

- Add replay tests for identical signals at 50, 75, and 100 PPS.
- Introduce 50 ms buckets and time-defined windows.
- Normalize or reset derivative state across gaps.

### Phase 1C - Common gain, quiet reference, and recent quality

- Add common-gain invariance and local-change sensitivity tests.
- Add frozen slow-reference tests.
- Add packet/SNR/carrier-health quality tests.

### Phase 1D - Usefulness profile and field acceptance

- Generate a versioned profile from independent recorded sessions.
- Replay old and new captures against the same algorithm version.
- Run the final empty-field, object-removal, and packet-rate acceptance set.

Each slice is independently tested and reviewable. A later slice must not hide a
regression introduced by an earlier one.

## Test-First Acceptance Matrix

Host tests are written and observed failing before each production change.

1. Identical or one-count-quantized calibration samples produce a finite robust
   scale and quiet frames remain below activity thresholds.
2. Dead, saturated, grossly noisy, and missing carriers are not selected.
3. Twelve selected carriers remain spectrally distributed and deterministic.
4. A common multiplicative amplitude shift does not raise motion, presence, or
   impact above 0.2.
5. A local change affecting a subset of carriers still raises motion and
   presence above 0.6 in the synthetic fixture.
6. Equivalent continuous-time fixtures sampled at 50, 75, and 100 PPS have peak
   score differences at most 0.10 and threshold-crossing times within 100 ms.
7. A gap over 250 ms lowers quality and does not create an impact spike.
8. Quiet drift is absorbed slowly; an event candidate freezes the reference.
9. A static object removal returns presence below 0.25 after the documented
   quiet-recovery interval instead of remaining stuck high.
10. All public scores remain finite and bounded in `[0, 1]`.

Existing host, Python, JavaScript, and ESP-IDF build checks remain mandatory.

## Field Acceptance Gate

- Ten-minute empty-field activity-frame ratio is below 1% on each healthy link.
- No receiver remains high after object removal and quiet recovery.
- Feature timing remains equivalent while packet rate varies from 50 to 100 PPS.
- Common RF-level disturbances do not become local activity on all links.
- Added response latency measured from replay/serial timestamps is below 150 ms.
- Results, algorithm version, topology, channel, and profile fingerprint are
  recorded; thresholds are not changed without new evidence.

## Resource and Compatibility Constraints

- Additional calibration state: less than 32 KiB.
- Steady-state pipeline state remains bounded and uses no per-frame heap
  allocation.
- Feature scoring remains O(number of selected carriers) per CSI frame.
- Calibration structure semantic changes require an API version bump and all
  host fixtures must migrate in the same slice.
- Receiver images remain identical except for node identity/configuration.
- Phase 1 must not require coordinator event-state changes to pass its tests.

## Rollback and Failure Behavior

- Each implementation slice is committed separately.
- Failure to obtain 12 healthy carriers causes explicit calibration failure and
  restart, not a low-quality silent fallback.
- A mismatched usefulness profile is ignored with a visible diagnostic.
- Invalid SNR lowers confidence only when the value is genuinely valid; missing
  metadata cannot suppress sensing indefinitely.
- If a field acceptance gate fails, preserve the capture and revert or revise
  the smallest responsible slice before proceeding to Phase 2.


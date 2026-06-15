# Relative Spatial Response Design

Date: 2026-06-16

## Goal

Make live spatial changes visually legible while preserving ESP32 judgments
and raw evidence exactly as received.

## Design

The dashboard continues to display absolute fused and per-node evidence in
tables and traces. Only the qualitative spatial field changes from absolute
per-node presence to a relative disturbance score.

For each available node, the browser derives a stable baseline from the older
part of its bounded presence history. The newest samples are excluded so an
active disturbance does not immediately become its own baseline. Spatial
response is the positive current presence change above that baseline, scaled
for display and combined with current motion and impact response. A stable
node therefore fades toward zero, while a wave or object change near a link
brightens its region.

If history is insufficient, the node contributes no relative field. Stale or
unhealthy nodes remain excluded. ESP32 events remain the only source of
completed persistent-change and fall-like verdicts.

## Acceptance

- Historical captures without per-node telemetry still do not invent a field.
- Live static scene visibly settles instead of remaining uniformly saturated.
- A hand wave produces a clear temporary local response.
- Bottle fall retains the ESP32 event verdict and affected-node highlight.
- All existing automated tests remain green.

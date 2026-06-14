# Event Outcome Verifier Design

Date: 2026-06-13

## Goal

Add an explainable second-stage verifier that distinguishes a transient
disturbance such as a hand wave from a fall-like outcome such as a tipped
bottle that causes a persistent presence change followed by low motion.

## Evidence And Decision

The cue-aligned hand-wave and bottle-fall episodes overlap in motion duration,
node motion-to-impact ratio, and peak ordering. The bottle sample was
incorrectly classified as `SUSTAINED_MOTION`. Event shape remains useful
evidence for visualization, but it must not produce a semantic action verdict
by itself.

The selected design is an independent standard-C `event_outcome` component.
It preserves the existing protocol v1 and receiver firmware. The legacy fall
detector remains as a comparison signal and is not the verifier's sole input.

## State And Data Flow

The verifier has two states:

- `IDLE`: maintain a slow environmental presence baseline only during healthy,
  low-motion periods outside disturbance holdoff.
- `VERIFYING`: bind to one eligible completed episode and collect ten seconds
  of post-event presence, motion, and node-health evidence.

Every fused observation with motion at or above 0.20 refreshes a three-second
baseline holdoff. This prevents short quiet gaps inside a physical action from
contaminating the pre-event baseline without letting noisy impact-only
episodes permanently block baseline acquisition.

An eligible outcome candidate must have a motion peak at or above 0.30, at
least 1500 ms of continuous motion, and multi-node impact consensus. These
gates exclude all candidates in the recorded empty-scene sample while
retaining the cue-aligned hand-wave and bottle-fall episodes. New candidates
are ignored while one outcome is being verified.

Episode motion runs and outcome verification accept at most 250 ms between
valid evidence samples. Longer scheduling or serial stalls remain visible in
elapsed time but cannot fabricate sustained motion or healthy low-motion
evidence.

After a `FALL_LIKE_OUTCOME`, baseline learning remains locked so the changed
scene cannot silently become the new normal. The frozen normal baseline
remains available for later outcome checks, including after the object is
restored, but learning resumes only when the coordinator is reinitialized.

## Verdicts

After ten seconds:

- `FALL_LIKE_OUTCOME`: healthy evidence ratio is at least 80%, average
  post-event presence is at least 0.60, presence increased at least 0.15 over
  the frozen baseline, and low-motion time ratio is at least 80%.
- `RECOVERED_OR_UNCHANGED`: node health is sufficient but the persistent
  change and stillness conditions are not all met.
- `INSUFFICIENT_EVIDENCE`: the pre-event baseline is not ready or healthy
  evidence ratio is below 80%.

These names deliberately describe the observed radio outcome rather than
claiming medical-grade human fall recognition.

## Explainability Output

The coordinator emits structured `EVENT` records tied to the source
`episode_id`:

- `OUTCOME_START`: frozen baseline and baseline sample count.
- `OUTCOME_END`: verdict, reason, duration, baseline presence, post-event
  presence average, presence delta, low-motion ratio, and healthy ratio.

The existing `EPISODE_START` and `EPISODE_END` records remain available for
the future timeline visualization. Shape-only episode verdicts become
conservative `UNKNOWN`.

## Boundaries

- No feature-protocol v2.
- No receiver firmware changes.
- No machine-learning classifier in this increment.
- No Web UI in this increment.
- No automatic alarm action from the new verdict until controlled hardware
  validation passes.

## Tests

Host tests must cover:

- stable baseline acquisition and disturbance holdoff;
- hand-wave-like recovery or unchanged outcome;
- bottle-fall-like persistent change and stillness;
- insufficient node health;
- missing baseline;
- timer wraparound and null safety;
- strict parsing of the new structured event records.

After host and ESP-IDF builds pass, controlled empty-scene, hand-wave, and
bottle-fall captures will validate thresholds before the verdict drives any
alarm.

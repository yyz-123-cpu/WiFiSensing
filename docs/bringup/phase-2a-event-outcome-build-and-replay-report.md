# Phase 2A Event Outcome Build And Replay Report

Date: 2026-06-14

## Scope

This increment adds a coordinator-side second-stage outcome verifier. Event
episodes remain explainable action-shape evidence, but no longer claim
`SUSTAINED_MOTION` or `IMPACT_LIKE` from peak order alone. Eligible episodes
are followed for ten seconds and classified from persistent presence change,
low motion, and node health.

Protocol v1, all receiver images, and the legacy fall detector remain
unchanged.

## Eligibility And Outcome Gates

- Baseline updates only with at least two active nodes, motion below 0.20, and
  at least three seconds since the last motion at or above 0.20.
- Outcome verification starts only when episode motion peak is at least 0.30,
  continuous motion is at least 1500 ms, and peak impact consensus includes at
  least two nodes.
- `FALL_LIKE_OUTCOME` requires ten-second healthy ratio at least 0.80,
  post-event presence at least 0.60, presence delta at least 0.15, and
  low-motion ratio at least 0.80.
- Evidence intervals longer than 250 ms do not count toward continuous motion,
  healthy evidence, or low-motion evidence, preventing a scheduling or serial
  stall from fabricating eligibility or stillness.
- A `FALL_LIKE_OUTCOME` freezes baseline learning until coordinator
  reinitialization. The original normal baseline remains available for later
  outcome checks and cannot absorb a transient or unchanged fallen scene.

## Existing-Capture Replay

The current logic was replayed against the three structured captures that
motivated the design. Replay is an offline equivalence check and does not
replace post-flash hardware acceptance.

| Capture | Eligible Outcome Result |
| --- | --- |
| Empty scene | no outcome candidate |
| Cue-aligned hand wave, episode 90 | `RECOVERED_OR_UNCHANGED` |
| Cue-aligned bottle fall, episode 242 | `FALL_LIKE_OUTCOME` |

Hand-wave episode 90 replay evidence:

- baseline samples: 46
- baseline presence: 0.591
- post-event presence: 0.588
- presence delta: -0.003
- low-motion ratio: 0.65
- healthy ratio: 1.00

Bottle-fall episode 242 replay evidence:

- baseline samples: 50
- baseline presence: 0.590
- post-event presence: 0.750
- presence delta: 0.160
- low-motion ratio: 0.98
- healthy ratio: 1.00

Replay and independent review exposed the following failure modes before
flashing:

- refreshing holdoff for every noisy impact-only episode prevented baseline
  readiness;
- allowing short low-amplitude motion episodes produced an empty-scene false
  outcome;
- counting a long observation gap as healthy stillness could fabricate
  evidence;
- counting a long episode gap as continuous motion could fabricate outcome
  eligibility;
- relearning immediately after a fall-like outcome could absorb the changed
  scene into the baseline;
- allowing automatic recovery observations to unlock a fall-like baseline
  could absorb an unchanged fallen scene;
- emitting `OUTCOME_START` before `EPISODE_END` made the timeline harder to
  consume;
- permissive outcome parsing could preserve malformed structured records.

The final motion-based holdoff, sustained-motion eligibility, bounded evidence
interval, baseline lock, event ordering, and strict parsing rules resolve
these findings.

## Verification

| Check | Result |
| --- | --- |
| Host CTest ordinary | 8/8 passed |
| Host CTest strict (`-Wall -Wextra -Werror -pedantic`) | 8/8 passed |
| Python tests | 30/30 passed |
| ESP-IDF v5.5.1 full coordinator build | passed |
| Final independent review | no reproducible medium/high findings |
| Feature protocol | v1, unchanged |

Fresh full ESP-IDF builds occasionally encountered a transient GCC internal
compiler error while compiling the unrelated IDF `esp_lcd` component. Retrying
the same build completed successfully without source or toolchain changes.

## Coordinator Image

- Source commit: `80e9e92`
- Build path: `C:\codex-wifi-build\coordinator-80e9e92`
- Image: `C:\codex-wifi-build\coordinator-80e9e92\wifi_sensing.bin`
- Size: `777776` bytes (`0xbde30`)
- App partition remaining: `0x421d0` bytes, 26%
- SHA-256:
  `F9ED371D6E5191B898812466F79DD61BCEA20C57F7B0EAA2A16F297560EFAB44`

Generated configuration confirms:

- coordinator role only;
- receiver node 1 MAC `e0:72:a1:f3:bb:f4`;
- receiver node 2 MAC `e0:72:a1:f4:ba:e8`;
- receiver node 3 MAC `e0:72:a1:f5:2e:bc`;
- 100 sensing probes per second;
- 10 feature reports per second;
- 921600 baud structured serial output.

## Decision

Software, replay, and build gate: **PASS**

The new outcome verdict remains diagnostic until controlled post-flash
empty-scene, hand-wave, and bottle-fall validation passes. No board was reset
or flashed during this increment.

# Phase 2A Explainable Event Episode Build Report

Date: 2026-06-13

## Scope

This increment adds a coordinator-side event episode tracker without changing
the one-transmitter, three-receiver topology or protocol v1. It groups motion
and impact observations, records peak ordering and per-node evidence, and emits
structured `EPISODE_START` and `EPISODE_END` records for later dashboard
visualization and replay.

The existing fall detector remains unchanged. The new verdicts are diagnostic
evidence until repeated local samples establish suitable gating thresholds.

## Source

- Feature commit: `485b5c5`
- Review-fix commit: `ab5d399`
- Feature protocol: v1, fixed 30-byte packet

Independent review findings were fixed before the final build:

- impact-only episodes no longer become sustained-motion verdicts;
- motion duration is the longest continuous active-motion run;
- episode-end records require valid per-node peak fields.

## Verification

| Check | Result |
| --- | --- |
| Host CTest ordinary | 7/7 passed |
| Host CTest strict (`-Wall -Wextra -Werror -pedantic`) | 7/7 passed |
| Python tests | 26/26 passed |
| ESP-IDF v5.5.1 coordinator build | passed |
| Extra UBSan host build | unavailable because the installed MinGW lacks `libubsan` |

## Coordinator Image

- Build path: `C:\codex-wifi-build\coordinator-ab5d399`
- Image: `C:\codex-wifi-build\coordinator-ab5d399\wifi_sensing.bin`
- Size: `775600` bytes (`0xbd5b0`)
- App partition remaining: `0x42a50` bytes, 26%
- SHA-256:
  `7258A6DAC2044AE64E7CB19B9F2CED82010137992D32A7F03EBBC8702B64A6FD`

Generated configuration confirms:

- coordinator role only;
- receiver node 1 MAC `e0:72:a1:f3:bb:f4`;
- receiver node 2 MAC `e0:72:a1:f4:ba:e8`;
- receiver node 3 MAC `e0:72:a1:f5:2e:bc`;
- 100 sensing probes per second;
- 10 feature reports per second.

## Decision

Software and build gate: **PASS**

No hardware was reset or flashed during this increment. The next controlled
step is to flash only COM3 with the new coordinator image, observe structured
episode logs in an empty scene, and then collect audio-cued hand-motion and
bottle-fall validation samples.


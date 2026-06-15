# Phase 2A Local Persistent Change Build Report

Date: 2026-06-15

## Scope

The coordinator now rejects local-change candidates whose frozen per-node
presence baseline is already above `0.45`. Such nodes lack enough reliable
positive dynamic range and can otherwise turn ordinary RSSI drift into a
false persistent-change verdict.

The gate does not change the existing low-baseline candidate debounce,
ten-second verification, motion requirement, or node-health requirement.

## Root Cause And Fix

During the upright hardware baseline, receiver node 1 drifted from a frozen
presence baseline of `0.53` to saturation at `1.00`. The previous delta-only
qualification admitted the node and produced a false
`LOCAL_PERSISTENT_CHANGE`.

The fix adds `LOCAL_CHANGE_BASELINE_MAX_PRESENCE=0.45`. A node above this
baseline cannot start a local-change candidate. Stable low-baseline nodes
remain eligible.

## Verification

The new host regression test first failed against the old implementation,
reproducing the node-1 false candidate. It passed after the gate was added.

| Verification | Result |
| --- | --- |
| Ordinary host CTest | 9/9 passed |
| Strict host CTest (`-Wall -Wextra -Werror -pedantic`) | 9/9 passed |
| Python tests | 34/34 passed |
| ESP-IDF v5.5.1 coordinator build | Passed |
| Flash write/hash verification on COM3 | Passed |

Final coordinator image:

- Path: `C:\codex-wifi-build\coordinator-baseline-gate3\wifi_sensing.bin`
- Size: `780816` bytes (`0xbea10`)
- App partition free: `26%`
- SHA-256:
  `9662C4A5053E6661313A90798F710398D07ECA9978548BF0BDBC6687C80C1E5F`
- Console and monitor baud: `921600`
- Coordinator MAC: `dc:b4:d9:2b:dc:28`
- Bound receiver MACs:
  `e0:72:a1:f3:bb:f4`, `e0:72:a1:f4:ba:e8`,
  `e0:72:a1:f5:2e:bc`


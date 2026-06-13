# Phase 2A Four-Board Bring-Up Checklist

This checklist brings up one coordinator and three receiver nodes for the
desktop-scale multi-node fusion milestone.

## Physical Coordination Rule

For every physical action:

1. Explain the exact action and expected observation.
2. Stop and wait for the operator to say they are ready.
3. Announce that capture or flashing has started.
4. Wait for the operator to report completion.
5. Only then label and analyze the evidence.

Never infer that a board was moved, reset, disconnected, or acted upon.

## Verified Build Record

- Source commit: `dec9749`
- ESP-IDF: v5.5.1
- Fixed channel: 6
- Coordinator station MAC: `02:00:00:00:00:01`
- Current receiver node 1 factory MAC: `e0:72:a1:f3:bb:f4`
- Receiver node 2 factory MAC: `e0:72:a1:f4:ba:e8`
- Receiver node 3 factory MAC: `e0:72:a1:f5:2e:bc`

| Image | Build directory | Size | SHA-256 |
| --- | --- | ---: | --- |
| Coordinator | `C:\codex-wifi-idf-build\firmware\build-coordinator-dec9749` | 772880 | `9265309B15CB06BDF4C16CEAAAFFD829B75E7B266F4262E322A84C68110B8BE1` |
| Receiver 1 | `C:\codex-wifi-idf-build\firmware\build-receiver1-dec9749` | 778656 | `48A1BBCFCCD8B2EA99A2AD08ACE0D10CCF707376E2EC3DCF7C270A05DF30634C` |
| Receiver 2 | `C:\codex-wifi-idf-build\firmware\build-receiver2-dec9749` | 778672 | `5F79091CE0353FC1A3B3CD39390D8114A14BE770B102A5211F9EF61D19E4B517` |
| Receiver 3 | `C:\codex-wifi-idf-build\firmware\build-receiver3-dec9749` | 778672 | `6F9309AACED05648B39FFCA7C9D731E03FE09896FB0B6DFC7DBBF43C9CB1D58A` |

Generated configurations were verified to contain one coordinator role and
three receiver roles with unique node IDs 1, 2, and 3.
All four images were built in new isolated directories from source commit
`dec9749`. The generated coordinator configuration binds all three identified
factory MACs, and receiver configurations select unique node IDs 1, 2, and 3.

## Stage A: Two-Board Feature-Uplink Proof

Status: **PASS** on 2026-06-13.

Evidence and measured results:
`docs/bringup/phase-2a-stage-a-uplink-report.md`

Use the currently identified boards without moving them:

- COM3: coordinator
- COM4: receiver node 1

Flash the coordinator image to COM3 and receiver 1 image to COM4. Start
structured serial capture on both ports, then reset both boards only after the
operator confirms readiness.

After receiver calibration, require:

```text
COM4: CALIBRATION,node=1,status=ready
COM4: FEATURE,node=1 at 8-12 Hz
COM3: FUSION with active=1,degraded=1
COM3: ingress_overflows=0,decode_errors=0,rejected_features=0
```

`active=1,degraded=1` is expected in this stage. Any nonzero rejected-feature
count means the configured node-1 MAC binding or packet ordering must be
investigated before connecting more boards.

## Stage B: Identify The Remaining Boards

Status: **PASS** on 2026-06-13. All four ports and factory MACs are recorded,
and the coordinator image has been rebuilt with static node-ID bindings.

Connect only one unidentified board at a time so port and MAC cannot be
confused. Record:

| Role | Port | Factory MAC | Physical marking |
| --- | --- | --- | --- |
| Coordinator | COM3 | `dc:b4:d9:2b:dc:28` | |
| Receiver 1 | COM4 | `e0:72:a1:f3:bb:f4` | |
| Receiver 2 | COM5 | `e0:72:a1:f4:ba:e8` | Candidate node 2 |
| Receiver 3 | COM8 | `e0:72:a1:f5:2e:bc` | Candidate node 3 |

Read each MAC:

```powershell
$idfPython = 'E:\software\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe'
& $idfPython -m esptool --chip esp32s3 -p COMx read_mac
```

Write receiver 2 and 3 MACs into `firmware/sdkconfig.coordinator`, rebuild the
coordinator in a new isolated build directory, and record its new hash. Do not
accept unconfigured or dynamically claimed node identities.

## Stage C: Flash And Place Four Boards

Flash status: **PASS** on 2026-06-13.

Three-node transport smoke evidence:
`docs/bringup/phase-2a-three-node-smoke-report.md`

Placement status: **PASS** on 2026-06-13. The final desktop coordinates,
region labels, and antenna orientations are frozen in
`docs/bringup/phase-2a-desktop-scene-v1.md`.

Flash exactly one role to each recorded port:

| Role | Defaults file |
| --- | --- |
| Coordinator | `sdkconfig.coordinator` |
| Receiver 1 | `sdkconfig.receiver1` |
| Receiver 2 | `sdkconfig.receiver2` |
| Receiver 3 | `sdkconfig.receiver3` |

Freeze and record the desktop coordinates and antenna orientations before
calibration. Divide the desktop into door, activity, and bed regions. Do not
move boards after calibration.

## Stage D: Transport And Degraded-Mode Gate

Capture all four serial ports for at least five minutes after all three
receivers report successful calibration.

Require:

| Metric | Gate |
| --- | --- |
| Coordinator TX | 95-105 PPS |
| Receiver CSI rate | at least 80 PPS per receiver |
| Receiver feature rate | 8-12 Hz per receiver |
| Fusion active nodes | 3 during healthy operation |
| Ingress overflows | 0 |
| Decode errors | 0 |
| Rejected features | 0 after startup |
| Unexpected reset/crash | 0 |

Disconnect one receiver only after an explicit start instruction. Require
`stale=1` after 500 ms, `offline=1` after 3000 ms, `degraded=1`, and continued
global motion/presence output. Reconnect it and require automatic recovery to
three active nodes without consuming old features.

## Stage E: Impact-Then-Stillness Gate

Use a repeatable mechanical bottle-tip fixture with fixed release and resting
positions. Preserve raw logs and independent action markers.

| Scenario | Repeats | Required result |
| --- | ---: | --- |
| Impact followed by at least 12 s stillness | 20 | at least 18 `FALL_SUSPECTED` |
| Impact followed by immediate recovery | 20 | 0 `FALL_SUSPECTED` |
| Normal fast movement without impact/stillness | 20 | at most 1 `FALL_SUSPECTED` |
| Object placement/upright action | 20 | at most 1 `FALL_SUSPECTED` |

Score impact candidates and final alarms separately. If current protocol-v1
evidence cannot separate the scenarios, preserve the captures and implement
protocol v2 event evidence. Do not lower the single-node impact threshold to
force a pass.

## Completion Decision

Phase 2A remains incomplete until four-board transport, degraded operation,
and the repeatable event matrix pass. Afterward, re-run and update the formal
Phase 1 impact completion gate.

# Phase 2B Upper-Computer Dashboard Demo Report

Date: 2026-06-15

## Result

The first Phase 2B upper-computer dashboard is complete and ready for
historical-replay demonstration on Windows or Raspberry Pi 5.

The dashboard presents a restrained scientific-instrument interface, the
frozen 60 cm by 50 cm scene, a clearly labeled qualitative response plot,
evidence traces, Chinese verdicts, event evidence, recording, and replay.
Completed verdicts remain sourced only from ESP32 `EVENT` records. The
dashboard does not draw a person, object outline, or claim physical imaging.

## Launch

Install the runtime dependencies:

```powershell
python -m pip install aiohttp pyserial
```

Replay the accepted bottle-fall capture:

```powershell
python -m dashboard.server `
  --replay captures/phase2a-local-gated-bottle-final-COM3-20260615-190614.jsonl `
  --host 127.0.0.1 `
  --port-http 8765
```

Open `http://127.0.0.1:8765/`.

For a Raspberry Pi LAN demonstration, use `--host 0.0.0.0`. For live Windows
capture after the new coordinator firmware is flashed:

```powershell
python -m dashboard.server `
  --port COM3 `
  --record captures/phase2b-live-demo.jsonl `
  --host 0.0.0.0 `
  --port-http 8765
```

Live recording creates both normalized evidence
`captures/phase2b-live-demo.jsonl` and the exact raw serial companion
`captures/phase2b-live-demo.jsonl.raw`.

On Raspberry Pi, replace `COM3` with the coordinator device path, commonly
`/dev/ttyACM0` or `/dev/ttyUSB0`.

## Verification

| Verification | Result |
| --- | --- |
| Python unit and service tests | 81/81 passed |
| Ordinary host CTest from ASCII worktree | 9/9 passed |
| Strict host CTest (`-Wall -Wextra -Werror -pedantic`) | 9/9 passed |
| JavaScript syntax check | Passed |
| Wide desktop render inspection | Passed |
| Narrow responsive render inspection | Passed |
| ESP-IDF v5.5.1 coordinator build | Passed |

Final telemetry-enabled coordinator image:

- Commit: `b0b3fa8`
- Path:
  `C:\codex-wifi-build\coordinator-phase2b-b0b3fa8\wifi_sensing.bin`
- Size: `781408` bytes (`0xbec60`)
- App partition free: approximately 25%
- SHA-256:
  `2C1E71ADFC2DEC9691CEECA4EFD916A7497452954E2CD974FAE1E98F891979A4`
- Role: coordinator
- Monitor baud: `921600`
- Receiver MACs:
  `e0:72:a1:f3:bb:f4`, `e0:72:a1:f4:ba:e8`,
  `e0:72:a1:f5:2e:bc`

## Historical Replay Acceptance

| Scenario | Final audience verdict | Engineering verdict | Result |
| --- | --- | --- | --- |
| Upright static | `环境稳定` | `NONE` | Pass |
| Hand wave | `环境稳定` after transient response | `NONE` | Pass |
| Bottle fall | `检测到局部状态改变` | `LOCAL_PERSISTENT_CHANGE`, node 2 | Pass |

The bottle replay ends with Node 2 framed in the scene plot and retains the
final historical verdict after replay stops. It also exposes the earlier
`FALL_LIKE_OUTCOME` event in the evidence log.

## Telemetry Extension

Existing Phase 2A captures contain fused values and event-localized node IDs,
but not continuous per-node presence. The dashboard therefore marks all three
links online and highlights the event-associated node without inventing a
response field.

The new coordinator image adds these backward-compatible `FUSION` fields:

```text
node1_motion,node1_presence,node1_impact,node1_weight
node2_motion,node2_presence,node2_impact,node2_weight
node3_motion,node3_presence,node3_impact,node3_weight
```

After that image is flashed to COM3, the dashboard can render a continuously
changing qualitative response field. Stale or low-quality nodes do not
contribute.

The service broadcasts stale-aware snapshots independently of serial
ingestion. A silent or slow browser therefore cannot keep old data marked
valid or block the serial reader. Completed verdicts clear on matching ESP32
recovery events, ready calibration, serial reconnect, or coordinator
`device_ms` restart detection.

## Remaining Gate

No board was flashed during this dashboard build. The next hardware gate is:

1. flash only COM3 with the telemetry-enabled coordinator image;
2. reset and preserve the current four-board scene;
3. verify the new `FUSION` fields and live spatial response;
4. repeat static, hand-wave, and bottle-fall live demonstrations;
5. deploy the same dashboard service on Raspberry Pi 5.

# Phase 3A Final Field Channel-1 Image Audit

Date: 2026-07-06

## Final Port Map

| Role | Port | Factory MAC |
| --- | --- | --- |
| TX / coordinator | COM9 | `28:84:85:86:64:b4` |
| N1 / receiver 1 | COM6 | `e0:72:a1:d2:58:38` |
| N2 / receiver 2 | COM12 | `e0:72:a1:d3:6b:dc` |
| N3 / receiver 3 | COM13 | `e0:72:a1:d2:6a:ac` |

## Findings

- The three receiver config overlays are identical except for `CONFIG_SENSING_NODE_ID`.
- The previously flashed receiver build `sdkconfig` files were also identical except for node ID.
- `CONFIG_SENSING_NODE_ID` only affects feature packet node ID, source-MAC routing, logs, and staggered report timing. It does not select a different sensing algorithm or a primary/secondary link mode.
- Firmware was moved from fixed Wi-Fi channel 6 to fixed channel 1 because the field laptop only saw a strong 2.4 GHz AP on channel 10. Channel 1 gives a cleaner separation than channel 6 in this field setup.
- ESP-IDF supports antenna selection only when the board exposes an antenna switch through GPIO. For the current receiver boards there is no firmware-visible antenna switch configured, so the PCB antenna cannot be disabled purely in software.

## Builds Flashed

| Role | Build directory | Channel |
| --- | --- | --- |
| TX | `firmware/build-coordinator-field-ch1-20260706` | 1 |
| N1 | `firmware/build-receiver1-field-ch1-20260706` | 1 |
| N2 | `firmware/build-receiver2-field-ch1-20260706` | 1 |
| N3 | `firmware/build-receiver3-field-ch1-20260706` | 1 |

All four images were flashed successfully with esptool hash verification.

## Post-Flash Observation

Dashboard record:

`D:\WiFiSensing\captures\final-field-ch1-COM9-20260706-140040.jsonl`

After a short settling window:

| Node | Presence avg | Motion avg | Impact avg | Quality avg |
| --- | ---: | ---: | ---: | ---: |
| N1 | 0.55 | 0.111 | 0.336 | 0.828 |
| N2 | 0.197 | 0.072 | 0.203 | 0.879 |
| N3 | 0.668 | 0.168 | 0.399 | 0.898 |

Channel 1 did not eliminate the N1/N3 high-presence bias. The current evidence points away from asymmetric receiver firmware and toward physical RF geometry, antenna/case effects, or baseline contamination.

## Next Test

1. Keep the scene empty and static.
2. Remove or lift the 3D-printed shells around N1 and N3, keeping antenna orientation and node positions otherwise unchanged.
3. Reset all three receivers and let them calibrate for at least 30 seconds.
4. Compare N1/N2/N3 presence averages for 30 seconds.
5. If N1/N3 drop near N2, the shell or antenna clearance is the root cause. If not, swap the N2 antenna/cable with N1, then repeat to separate antenna hardware from physical position.

## Receiver Spike Filter Update

Date: 2026-07-06

After the channel-1 flash, node presence improved but short impact/motion spikes still appeared in the empty field. A receiver-side 3-frame median filter was added to the spatial residual stream before it feeds:

- the fast impact peak window;
- the medium motion/presence window;
- the static-occupancy rebase gate.

This targets one-frame CSI/RF spikes without applying a heavy low-pass delay to real multi-frame events.

Host verification:

`ctest --test-dir D:\WiFiSensing\build-host-tests --output-on-failure`

Result: 10/10 host tests passed.

Receiver images were rebuilt and flashed to:

| Role | Port | Build |
| --- | --- | --- |
| N1 | COM6 | `firmware/build-receiver1-field-ch1-20260706` |
| N2 | COM12 | `firmware/build-receiver2-field-ch1-20260706` |
| N3 | COM13 | `firmware/build-receiver3-field-ch1-20260706` |

Post-filter 60-second empty-field API validation:

| Metric | Average | p90 | Max |
| --- | ---: | ---: | ---: |
| Fusion motion | 0.064 | 0.08 | 0.12 |
| Fusion presence | 0.277 | 0.36 | 0.42 |
| Fusion impact | 0.145 | 0.20 | 0.32 |
| N1 presence | 0.308 | 0.45 | 0.54 |
| N2 presence | 0.211 | 0.23 | 0.28 |
| N3 presence | 0.309 | 0.51 | 0.55 |

Verdict distribution: 120/120 samples were `环境稳定`.

Next gate: perform hand-wave and bottle-topple validation to make sure the filter reduces empty-field false motion without suppressing real events.

## Field PPS And Static-Rebase Update

Date: 2026-07-06

After the receiver spike-filter flash, all three receivers stayed offline on the dashboard. Direct receiver serial logs showed CSI was arriving, but at only about 58-77 pps in the larger final field setup:

- N1: about 77 pps
- N2: about 67 pps
- N3: about 58-68 pps

The previous calibration gate required `CONFIG_SENSING_MIN_CALIBRATION_PPS=80`, so calibration restarted forever. The gate was reduced to 50 pps while keeping `CONFIG_SENSING_TARGET_PPS=100`; runtime `loss_rate` and `quality_score` still down-weight lower-rate links in fusion.

New receiver builds:

| Role | Port | Build |
| --- | --- | --- |
| N1 | COM6 | `firmware/build-receiver1-field-ch1-pps50-20260706` |
| N2 | COM12 | `firmware/build-receiver2-field-ch1-pps50-20260706` |
| N3 | COM13 | `firmware/build-receiver3-field-ch1-pps50-20260706` |

N3 then showed a sustained empty-field RSSI offset (`rssi_delta` around -5.5 to -6.5), which held `presence=0.55` even with low motion. The static RSSI rebase gate was updated to allow rebasing when the link is quiet by motion, even if the instantaneous impact score contains moderate RF noise. A regression test now covers a quiet RSSI shift with stable link noise.

Host verification:

`ctest --test-dir D:\WiFiSensing\build-host-tests --output-on-failure`

Result: 10/10 host tests passed.

Post-update 60-second empty-field API validation:

| Metric | Average | p90 | Max |
| --- | ---: | ---: | ---: |
| Fusion motion | 0.094 | 0.15 | 0.20 |
| Fusion presence | 0.090 | 0.20 | 0.30 |
| Fusion impact | 0.153 | 0.19 | 0.30 |
| N1 presence | 0.081 | 0.17 | 0.38 |
| N2 presence | 0.030 | 0.05 | 0.15 |
| N3 presence | 0.155 | 0.44 | 0.55 |

Verdict distribution: 117/120 samples were stable, 3/120 samples were activity. Last sample was stable with N1P=0.08, N2P=0.02, N3P=0.03, and fusion presence=0.04.

Next gate: validate that hand-wave remains detectable and bottle-topple is not suppressed by the new static-rebase path.

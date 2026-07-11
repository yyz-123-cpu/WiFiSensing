# WiFi Sensing Phase 1A Hardware and Phase 1B Agent Handoff

## Mission

Continue the ESP32-S3 Wi-Fi CSI competition project from the verified Phase 1A
software checkpoint. Complete the Phase 1A four-board hardware smoke test, then
write and execute the separate Phase 1B fixed-rate feature-timeline plan.

The original Codex task remains the final review and merge gate. Do not merge to
`main` without returning the evidence and commits for review.

## Operator Collaboration Rules

- Communicate with the operator in Chinese.
- Work one physical step at a time. Before resets, flashing, or movement/capture
  actions, explain exactly what will happen and wait for the operator to say
  they are ready.
- Never infer a human/object action from telemetry when the operator says no
  action occurred.
- For algorithm problems, inspect the approved references and existing evidence
  before proposing a change. Do not tune thresholds without a saved capture.
- Keep project files, captures, builds, and reports on `D:`. Do not move working
  artifacts to `C:` unless a tool has no alternative.
- The operator prefers stability over minimal latency and accepts up to roughly
  100-150 ms of added response latency.

## Authoritative Repository

```text
Repository: D:\WiFi感知
Remote:     https://github.com/yyz-123-cpu/WiFiSensing.git
Branch:     codex/phase1-robust-csi-features
Remote ref: origin/codex/phase1-robust-csi-features
Latest documentation commit: a2b369f
Latest firmware/source commit: fb90fb4
```

Start by running:

```powershell
Set-Location 'D:\WiFi感知'
git status --short --branch
git log --oneline --decorate -12
```

Expected: clean worktree on `codex/phase1-robust-csi-features`, tracking the
remote branch. Do not reset, clean, or discard unexpected user changes.

## Required Reading Order

1. `docs/handoffs/2026-07-11-phase1a-hardware-phase1b-agent-handoff.md`
2. `docs/handoffs/current-context.md`
3. `docs/superpowers/specs/2026-07-10-phase-1-robust-csi-feature-foundation-design.md`
4. `docs/superpowers/plans/2026-07-10-phase-1a-robust-calibration-and-carrier-health.md`
5. `docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`

## Project Truth

- Hardware: one TX/coordinator plus three ESP32-S3 receivers.
- Radio: fixed Wi-Fi channel 1; target 100 CSI PPS; calibration accepts at least
  50 PPS; feature reports are 10 Hz.
- Current feature protocol is version 1 and exactly 30 bytes.
- Current event inference is rule based. No `.espdl` model is deployed yet.
- Offline edge baseline holdout accuracy is 0.56. The values 92.43%, 232 ms,
  and 127 KB are targets, not current measurements.
- Phase 1A changes receiver feature extraction only. Fusion, event semantics,
  and the dashboard were intentionally not changed.

## Phase 1A Implementation Already Complete

The branch contains:

- `dae4c7e` - robust log-amplitude histogram calibration;
- `d19a712` - dead/saturated/noisy carrier rejection;
- `5812208` - reject the 65,536th calibration frame before uint16 counters can
  distort ratios;
- `d590adc` - deterministic region-first spectral carrier selection;
- `fb90fb4` - backward-compatible calibration health diagnostics;
- `a2b369f` - verification evidence and plan status.

Implemented behavior:

- fixed 64-bin log-amplitude histogram per carrier;
- center from median and scale from max of MAD, IQR, and one-count quantization
  floor;
- dead, saturation, cohort-noise, and missing-carrier gates;
- 12 spectrally distributed carriers with minimum index spacing 2;
- sensing-core API version 3;
- serial calibration fields `healthy`, `dead`, `saturated`, and `noisy`.

Do not redesign these mechanisms during the hardware smoke. A failed smoke must
produce evidence first.

## Verified Software Evidence

At source commit `fb90fb4`:

```text
Normal Host CTest: 10/10 PASS
Strict Host CTest: 10/10 PASS
Strict flags: -Wall -Wextra -Werror -pedantic
Python: 118/118 PASS
sensing_calibrator_t: 25748 bytes
sensing_pipeline_t: 1208 bytes
sensing_calibration_t: 124 bytes
```

Host and IDF builds must use a real ASCII worktree because MinGW/IDF dependency
generation is unreliable from the Chinese source path.

Existing ASCII worktree:

```text
D:\wifi-sensing-phase1a-host
```

It is detached at firmware source commit `fb90fb4`. Generated build output is
not committed.

## Built Images

All images were built with ESP-IDF 5.5.1 from `fb90fb4`:

| Role | Image | Bytes | SHA-256 |
|---|---|---:|---|
| TX/coordinator | `D:\wifi-sensing-phase1a-host\firmware\build-phase1a-coordinator\wifi_sensing.bin` | 784368 | `E4257C8AAD9F5A078B422FC6F967E6232E63E2203AA7D8636A7B5060FD0AC602` |
| N1 | `D:\wifi-sensing-phase1a-host\firmware\build-phase1a-receiver1\wifi_sensing.bin` | 784144 | `5158A06D4B96124955550C271F940A32876438C77ADBDC0261B82345B231756B` |
| N2 | `D:\wifi-sensing-phase1a-host\firmware\build-phase1a-receiver2\wifi_sensing.bin` | 784160 | `96434D038B6EDCCF68DBB37598984DD41D46EA017AE680D1118A04B22F92ADD7` |
| N3 | `D:\wifi-sensing-phase1a-host\firmware\build-phase1a-receiver3\wifi_sensing.bin` | 784160 | `9F8EA9ABF387EE5FCA836B2E8160389B127CB1528958E810F527D47D0896DFDA` |

Each build directory also contains its own bootloader, partition table, and
`flash_args` file. Generated configs were inspected: coordinator has only the
coordinator role; receivers have node IDs 1, 2, and 3 respectively.

No Phase 1A image has been flashed yet.

## Hardware Identity Map

Never flash by remembered COM number. COM numbering changes after reconnects.
Read and map factory MACs first.

```text
TX  28:84:85:86:64:b4
N1  e0:72:a1:d2:58:38
N2  e0:72:a1:d3:6b:dc
N3  e0:72:a1:d2:6a:ac
```

Last historical ports were TX COM9, N1 COM6, N2 COM12, N3 COM13, but these are
not authoritative.

First enumerate without resetting boards:

```powershell
[System.IO.Ports.SerialPort]::GetPortNames() | Sort-Object
```

At handoff creation no COM ports were detected. Ask the operator to connect all
four boards. Stop any dashboard/serial capture process before reading MACs or
flashing because serial ports are exclusive.

Use the ESP-IDF Python environment for `esptool read_mac`:

```powershell
$env:IDF_PATH = 'E:\software\Espressif\frameworks\esp-idf-v5.5.1'
$env:IDF_TOOLS_PATH = 'E:\software\Espressif'
$env:IDF_PYTHON_ENV_PATH = 'E:\software\Espressif\python_env\idf5.5_py3.11_env'
$idfPython = "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe"
& $idfPython -m esptool --chip esp32s3 -p COMx read_mac
```

Record the new COM-to-MAC map in the handoff/evidence report before flashing.

## Flash Gate

Before flashing:

1. Tell the operator which mapped port will receive which role.
2. Verify each image hash again.
3. Verify the build-local `config/sdkconfig.h` role and receiver node ID.
4. Ask the operator for explicit readiness.

Flash using each build directory's own flash arguments. Do not reuse one
receiver build directory for another node.

Example, after substituting the verified role build and mapped port:

```powershell
Push-Location 'D:\wifi-sensing-phase1a-host\firmware\build-phase1a-receiver1'
& $idfPython -m esptool --chip esp32s3 -p COMx write_flash '@flash_args'
Pop-Location
```

After flashing, verify local boot logs:

```text
TX: role=coordinator
N1: role=receiver,node=1
N2: role=receiver,node=2
N3: role=receiver,node=3
```

If any node identity is wrong, stop. Do not continue with calibration.

## Phase 1A Hardware Smoke Procedure

Scene requirements:

- all four nodes and antennas fixed in the final geometry;
- no person or bottle inside the sensing area;
- do not move cables, antennas, or the board during calibration/capture;
- dashboard closed while raw serial capture owns the ports.

Run simultaneous captures from TX and all three receivers. A coordinator-only
capture cannot prove receiver calibration diagnostics because `CALIBRATION`
lines are printed locally by each receiver.

Recommended duration: 150 seconds for every port, allowing 30 seconds of
calibration plus at least 120 seconds of post-calibration evidence.

For each mapped port use unique output files under `D:\WiFi感知\captures`:

```powershell
python tools\capture_serial.py --port COMx `
  --output captures\phase1a-smoke-role-TIMESTAMP.jsonl `
  --raw-output captures\phase1a-smoke-role-TIMESTAMP.log `
  --duration 150
```

Opening the serial port may reset a board. Start all four captures while the
scene is already empty and fixed. Do not ask the operator to perform an action.

Pass requirements:

- each receiver emits exactly one successful calibration for the run:
  `status=ready`;
- each receiver reports `healthy >= 12` and `overflows=0`;
- no panic, watchdog, brownout loop, stack overflow, or repeated reset;
- receiver feature output continues near 10 Hz after calibration;
- coordinator eventually reports all three receivers active, with no permanent
  stale/offline state;
- raw logs and JSONL files are preserved even if the run fails.

This short smoke does not prove the final 10-minute `<1%` false-activity gate.
Do not mark all of Phase 1 complete from this run.

On failure:

- preserve every log;
- identify the failed receiver and its health counts;
- do not change thresholds during the same run;
- compare with Espressif ESP-CSI calibration/quality behavior and the approved
  Phase 1 design before proposing a fix;
- return the evidence to the original review task if a production-code change
  is needed.

## Evidence and Commit After Smoke

Create a concise report under:

```text
docs/bringup/phase1a-robust-calibration-hardware-smoke.md
```

Record:

- date/time and physical topology;
- COM/MAC/role mapping;
- exact source commit and all image hashes;
- calibration lines for N1/N2/N3;
- frame/PPS/overflow/reset observations;
- capture filenames;
- PASS or FAIL against each smoke requirement.

Only after a real PASS:

- check Phase 1A plan Task 5 Step 6;
- mark Phase 1A complete in the master plan, not all of Phase 1;
- update `docs/handoffs/current-context.md`;
- commit the evidence on `codex/phase1-robust-csi-features`;
- push the branch, but do not merge `main`.

## Phase 1B Next Work

After the Phase 1A hardware smoke passes, create a new branch from the reviewed
Phase 1A branch:

```text
codex/phase1b-fixed-rate-timeline
```

Before production code, write:

```text
docs/superpowers/plans/2026-07-11-phase-1b-fixed-rate-feature-timeline.md
```

Use the already approved Phase 1 design. Phase 1B scope is only:

- 50 ms buckets / 20 Hz feature timeline;
- 300 ms fast and 1 s medium time semantics;
- timestamp wrap-safe elapsed-time calculations;
- gap handling over 250 ms without synthetic impact;
- equivalent continuous-time fixtures at 50, 75, and 100 PPS;
- added latency below 150 ms.

Phase 1B is not allowed to implement:

- common-gain normalization;
- SNR/recent quality composition;
- slow quiet-reference adaptation;
- task-usefulness profile generation;
- Phase 2 fusion/event changes;
- edge AI.

Use strict TDD. Required RED fixtures must show that the current frame-count
windows produce different physical timing at 50 and 100 PPS. Do not merely test
new helper functions.

## Return Package for Original Codex Review

Before requesting merge/review, provide:

- Phase 1A smoke report and capture filenames;
- current COM/MAC mapping;
- every new commit hash;
- Host normal/strict and Python counts;
- IDF build outputs and image hashes if code changed;
- Phase 1B replay comparison at 50/75/100 PPS;
- measured added latency;
- `git diff main...HEAD --stat`;
- any deviation from this handoff or approved design.

The original task should review the diff and evidence before merging to `main`
or beginning Phase 1C.

# Phase 1 Two-Board Hardware Checklist

Use this checklist for the first desktop-scale single-link CSI bring-up. Keep the
coordinator and receiver fixed during calibration, then move only the test
target through the link.

## Test Record

- Date:
- Operator:
- Firmware commit:
- Acceptance start:
- Acceptance end:
- Coordinator firmware SHA-256:
- Receiver firmware SHA-256:
- Coordinator JSONL capture:
- Coordinator raw capture:
- Receiver JSONL capture:
- Receiver raw capture:
- Coordinator board marking:
- Coordinator port:
- Coordinator antenna type:
- Coordinator factory MAC:
- Coordinator station MAC: `02:00:00:00:00:01`
- Receiver board marking:
- Receiver port:
- Receiver antenna type:
- Receiver factory MAC:
- Receiver node ID: `1`
- Fixed channel: `6`
- Board spacing (cm):
- Antenna orientation:
- Scene notes:

## 1. Connect And Identify Boards

1. Connect exactly two ESP32-S3 boards.
2. Record module markings and whether each board uses a PCB antenna or an
   external antenna connector before attaching or purchasing antennas.
3. Identify ports and define the values used by every later command:

```powershell
Get-CimInstance Win32_SerialPort | Select-Object DeviceID,Name,PNPDeviceID
$coordinatorPort = 'COMx'
$receiverPort = 'COMy'
if ($coordinatorPort -eq $receiverPort) { throw 'Coordinator and receiver ports must differ' }
```

Do not continue until the coordinator and receiver ports are unambiguous.

## 2. Build Isolated Roles

ESP-IDF cannot configure this project directly from the Chinese workspace path.
Use the ASCII worktree and keep one build-local `sdkconfig` per role.

```powershell
$asciiRepo = 'C:/codex-wifi-idf-build'
$sourceRepo = 'D:/WiFi感知'
$fw = "$asciiRepo/firmware"
$idf = 'E:/software/Espressif/frameworks/esp-idf-v5.5.1'
$idfPython = 'E:/software/Espressif/python_env/idf5.5_py3.11_env/Scripts/python.exe'
$env:IDF_PATH = $idf
$env:IDF_TOOLS_PATH = 'E:/software/Espressif'
$env:IDF_PYTHON_ENV_PATH = 'E:/software/Espressif/python_env/idf5.5_py3.11_env'
$env:ESP_ROM_ELF_DIR = 'E:/software/Espressif/tools/esp-rom-elfs/20241011'
$env:PATH = 'E:/software/Espressif/tools/cmake/3.30.2/bin;E:/software/Espressif/tools/ninja/1.12.1;E:/software/Espressif/tools/xtensa-esp-elf/esp-14.2.0_20241119/xtensa-esp-elf/bin;E:/software/Git/cmd;' + $env:PATH
$firmwareCommit = 'replace-with-recorded-full-commit'

& $idfPython -m esptool --chip esp32s3 -p $coordinatorPort read_mac
& $idfPython -m esptool --chip esp32s3 -p $receiverPort read_mac

if (git -C $asciiRepo status --porcelain) { throw 'ASCII worktree must be clean' }
git -C $asciiRepo checkout --detach $firmwareCommit
git -C $asciiRepo status --short --branch
git -C $asciiRepo rev-parse HEAD
$commit = git -C $asciiRepo rev-parse --short HEAD
$coordinatorBuild = "$fw/build-coordinator-$commit"
$receiverBuild = "$fw/build-receiver-$commit"

& $idfPython "$idf/tools/idf.py" -C $fw -B $coordinatorBuild `
  -D "SDKCONFIG=$coordinatorBuild/sdkconfig" `
  -D "SDKCONFIG_DEFAULTS=$fw/sdkconfig.defaults;$fw/sdkconfig.coordinator" `
  reconfigure build

& $idfPython "$idf/tools/idf.py" -C $fw -B $receiverBuild `
  -D "SDKCONFIG=$receiverBuild/sdkconfig" `
  -D "SDKCONFIG_DEFAULTS=$fw/sdkconfig.defaults;$fw/sdkconfig.receiver" `
  reconfigure build
```

Prove the generated configurations select different roles:

```powershell
Select-String `
  "$coordinatorBuild/config/sdkconfig.h",`
  "$receiverBuild/config/sdkconfig.h" `
  -Pattern 'CONFIG_SENSING_ROLE_|CONFIG_SENSING_WIFI_CHANNEL|CONFIG_SENSING_NODE_ID|CONFIG_SENSING_COORDINATOR_MAC|CONFIG_SENSING_TARGET_PPS|CONFIG_SENSING_FEATURE_REPORT_HZ|CONFIG_SENSING_CALIBRATION_SECONDS|CONFIG_SENSING_MIN_CALIBRATION_PPS|CONFIG_ESP_CONSOLE_UART_BAUDRATE'

Get-FileHash `
  "$coordinatorBuild/wifi_sensing.bin",`
  "$receiverBuild/wifi_sensing.bin" `
  -Algorithm SHA256
```

Expected:

- the ASCII worktree is clean and its commit matches `Firmware commit`;
- coordinator header contains only `CONFIG_SENSING_ROLE_COORDINATOR`;
- receiver header contains only `CONFIG_SENSING_ROLE_RECEIVER`;
- both builds complete without warnings from project sources.

## 3. Flash Roles

Replace the port placeholders with the recorded ports.

```powershell
& $idfPython "$idf/tools/idf.py" -C $fw -B $coordinatorBuild -p $coordinatorPort flash
& $idfPython "$idf/tools/idf.py" -C $fw -B $receiverBuild -p $receiverPort flash
```

Record the physical board-to-port mapping. Flashing performs a hard reset, so
both boards may already be running before capture starts.

## 4. Start Evidence Capture And Reset

Create unique filenames. The capture tool refuses to overwrite or append to an
existing file. Install the CLI-only serial dependency once if needed:

```powershell
$capturePython = 'E:/software/anaconda3/python.exe'
& $capturePython -m pip install pyserial
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$coordinatorJson = "$sourceRepo/captures/$stamp-acceptance-coordinator.jsonl"
$coordinatorRaw = "$sourceRepo/captures/$stamp-acceptance-coordinator.log"
$receiverJson = "$sourceRepo/captures/$stamp-acceptance-receiver.jsonl"
$receiverRaw = "$sourceRepo/captures/$stamp-acceptance-receiver.log"
New-Item -ItemType Directory -Force "$sourceRepo/captures" | Out-Null

& $capturePython "$sourceRepo/tools/capture_serial.py" --port $coordinatorPort `
  --output $coordinatorJson --raw-output $coordinatorRaw --duration 360

& $capturePython "$sourceRepo/tools/capture_serial.py" --port $receiverPort `
  --output $receiverJson --raw-output $receiverRaw --duration 360
```

Run the two capture commands in separate terminals. Once both are waiting,
manually reset the coordinator, then manually reset the receiver. Confirm the
coordinator port emits `HEALTH,role=coordinator` and the receiver port emits
`HEALTH,role=receiver`; otherwise the role-to-board mapping is wrong.
Perform both resets within 15 seconds of starting capture.

PowerShell variables are local to each terminal. Before starting each capture,
define that terminal's literal `$capturePython`, source path, port, and output
paths from the values recorded above.

## 5. Empty-Room Calibration

1. Fix both boards and antennas in their final desktop positions.
2. Remove hands, moving objects, and people from the direct link.
3. From the receiver reset, keep the scene still for at least 30 seconds.
4. Confirm the receiver prints:

```text
CALIBRATION,node=1,status=ready,...,csi_pps=...,overflows=0
```

Calibration must fail and restart if average valid CSI rate is below 80 PPS or
the queue overflows. Reposition the boards or reduce interference before
retrying.

The receiver JSONL must contain the successful calibration record. Do not start
the five-minute acceptance window until that record appears. The recorded
acceptance end must be at least 300 seconds after that record; restart capture
with new filenames if the remaining duration is shorter.

## 6. Five-Minute Link Acceptance

The 360-second captures include calibration plus at least five minutes of
post-calibration evidence.

Record the measured result:

| Metric | Requirement | Measured | Pass |
| --- | --- | --- | --- |
| Average coordinator TX attempt rate | 95-105 PPS | | |
| Coordinator synchronous send failures | always 0 | | |
| Average receiver CSI rate | at least 80 PPS | | |
| Receiver quality after calibration | average at least 0.80 | | |
| Receiver loss after calibration | average at most 0.20 | | |
| Queue overflow increase | 0 | | |
| Unexpected restart/crash signatures after first post-reset HEALTH | 0 | | |
| Calibration result | ready after a valid 30 s interval | | |
| Fresh feature output after calibration | 8-12 lines/s while CSI flows | | |

Inspect both raw logs in order. Ignore any pre-reset output. The single manual
reset performed after capture starts is expected and must occur before the
first post-reset structured HEALTH line. Any reset or crash signature after
that post-reset HEALTH line fails acceptance.

```powershell
Select-String $coordinatorRaw,$receiverRaw `
  -Pattern 'rst:|HEALTH,role=|Guru Meditation|abort\(\)|ESP_ERROR_CHECK failed|assert failed'
```

## 7. Desktop Sensing Checks

Start a second pair of captures with new filenames and `--duration 600`. Keep
both boards fixed for every check. Do not reset either board before the final
coordinator power-off check.

```powershell
$scenarioStamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$scenarioCoordinatorJson = "$sourceRepo/captures/$scenarioStamp-scenario-coordinator.jsonl"
$scenarioCoordinatorRaw = "$sourceRepo/captures/$scenarioStamp-scenario-coordinator.log"
$scenarioReceiverJson = "$sourceRepo/captures/$scenarioStamp-scenario-receiver.jsonl"
$scenarioReceiverRaw = "$sourceRepo/captures/$scenarioStamp-scenario-receiver.log"

& $capturePython "$sourceRepo/tools/capture_serial.py" --port $coordinatorPort `
  --output $scenarioCoordinatorJson --raw-output $scenarioCoordinatorRaw --duration 600

& $capturePython "$sourceRepo/tools/capture_serial.py" --port $receiverPort `
  --output $scenarioReceiverJson --raw-output $scenarioReceiverRaw --duration 600
```

Run these commands in separate terminals as above.

| Scenario | Duration / repeats | Expected observation | Result |
| --- | --- | --- | --- |
| Empty and still | 60 s | establish empty motion/presence/impact reference | |
| Hand moving through link | 60 s | motion and presence clearly exceed empty reference | |
| Short repeatable impact | 20 repeats | at least 16/20 impact peaks clearly exceed empty reference | |
| Coordinator powered off | at least 5 s | CSI PPS becomes 0, loss becomes 1, no stale FEATURE repeats | |

Perform the coordinator power-off check last. Keep the coordinator powered off
for the rest of the receiver capture and do not reconnect its USB cable during
this evidence window. Loss of the coordinator COM port and a nonzero exit from
its capture command are expected only for this final step; the receiver capture
must continue normally and prove the no-stale-feature behavior.

Save the JSONL filename, firmware commit, board spacing, channel, and any
parameter changes with the result. Do not tune thresholds without preserving
the before-and-after captures. After all sensing checks, confirm queue overflow
has not increased and the receiver raw log contains no restart/crash
signatures. The coordinator raw log must contain no such signature before its
expected final power-off.

## 8. Non-Hardware Completion Gate

Before declaring Phase 1 complete, record successful results for:

- Python parser/capture tests;
- host CTest ordinary build;
- host CTest strict warning build;
- isolated coordinator ESP-IDF build;
- isolated receiver ESP-IDF build.

## Acceptance Decision

- [x] Both role images were proven from generated configuration headers.
- [x] Each flashed port emitted its expected structured role.
- [x] Raw logs prove no unexpected restart or crash.
- [x] Receiver completed a valid 30-second calibration.
- [x] Five-minute link acceptance passed.
- [x] Empty, movement, impact, and coordinator-off checks were recorded.
- [x] JSONL capture and firmware commit were recorded.
- [x] All non-hardware completion gates passed.

Final result: `FAIL`

Failures and next action:

- Repeatable single-link impact discrimination failed for both finger taps and
  bottle tips. Do not lower the impact threshold to force a pass.
- Proceed with multi-node fusion, staged impact-then-stillness logic, and a
  repeatable mechanical action fixture, then re-run this completion gate.

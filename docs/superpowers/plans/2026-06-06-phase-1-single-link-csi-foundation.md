# Phase 1 Single-Link CSI Foundation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a reproducible ESP32-S3 firmware foundation that broadcasts sensing frames, receives CSI without blocking the Wi-Fi callback, extracts calibrated single-link features, and emits verifiable diagnostics.

**Architecture:** Standard-C algorithm and protocol components remain independent of ESP-IDF and run under host CTest. Thin ESP-IDF adapters own Wi-Fi, ESP-NOW, CSI callbacks, FreeRTOS tasks, and NVS. One firmware image is configured at build time as coordinator/transmitter or receiver so the first hardware milestone needs only two boards.

**Tech Stack:** ESP-IDF v5.5.1, ESP32-S3, C11, ESP-NOW, ESP-IDF CSI API, FreeRTOS, NVS, CMake/CTest, MinGW GCC, Python 3 standard library.

---

## Scope And Follow-On Plans

This plan implements only the stable single-link foundation. It deliberately stops before multi-node localization, fall-state fusion, and Web UI.

- Phase 2 plan: three-receiver feature transport, health weighting, regional fingerprints, localization, and trajectory.
- Phase 3 plan: suspected-fall state machine, SoftAP/Web UI, alarms, automated evaluation, and demo hardening.

## File Structure

```text
.gitignore
firmware/
  CMakeLists.txt
  sdkconfig.defaults
  main/
    CMakeLists.txt
    Kconfig.projbuild
    app_main.c
  components/
    sensing_core/
      CMakeLists.txt
      include/sensing_core.h
      sensing_core.c
    feature_protocol/
      CMakeLists.txt
      include/feature_protocol.h
      feature_protocol.c
    csi_receiver/
      CMakeLists.txt
      include/csi_receiver.h
      csi_frame_queue.c
      csi_receiver_idf.c
    radio_link/
      CMakeLists.txt
      include/radio_link.h
      radio_link.c
tests/host/
  CMakeLists.txt
  test_common.h
  test_sensing_core.c
  test_feature_protocol.c
  test_csi_receiver.c
tools/
  capture_serial.py
tests/python/
  test_capture_serial.py
docs/bringup/
  phase-1-hardware-checklist.md
```

`sensing_core` and `feature_protocol` may include only standard C headers. `csi_receiver` is split so its queue logic remains host-testable while its CSI adapter is compiled only by ESP-IDF. `radio_link` owns ESP-NOW and Wi-Fi initialization and does not contain sensing math.

## Reusable Commands

Run host tests from the repository root:

```powershell
cmake -S tests/host -B build/host -G "MinGW Makefiles"
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

Run an ESP-IDF build from `firmware`:

```powershell
$env:IDF_PATH='E:\software\Espressif\frameworks\esp-idf-v5.5.1'
$env:IDF_TOOLS_PATH='E:\software\Espressif'
$env:IDF_PYTHON_ENV_PATH='E:\software\Espressif\python_env\idf5.5_py3.11_env'
& "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe" "$env:IDF_PATH\tools\idf.py" set-target esp32s3
& "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe" "$env:IDF_PATH\tools\idf.py" build
```

## Task 1: Reproducible Scaffold And Host Test Harness

**Files:**
- Create: `.gitignore`
- Create: `firmware/CMakeLists.txt`
- Create: `firmware/sdkconfig.defaults`
- Create: `firmware/main/CMakeLists.txt`
- Create: `firmware/main/Kconfig.projbuild`
- Create: `firmware/main/app_main.c`
- Create: `firmware/components/sensing_core/CMakeLists.txt`
- Create: `firmware/components/sensing_core/include/sensing_core.h`
- Create: `firmware/components/sensing_core/sensing_core.c`
- Create: `tests/host/CMakeLists.txt`
- Create: `tests/host/test_common.h`
- Create: `tests/host/test_sensing_core.c`

- [ ] **Step 1: Write a failing host smoke test**

```c
#include "test_common.h"
#include "sensing_core.h"

int main(void)
{
    TEST_ASSERT_EQUAL_INT(1, sensing_core_api_version());
    return test_finish();
}
```

- [ ] **Step 2: Run the host test and verify RED**

Run the reusable host commands. Expected: compilation fails because `sensing_core.h` and `sensing_core_api_version()` do not exist.

- [ ] **Step 3: Add the minimal standard-C component and ESP-IDF scaffold**

Define this public API:

```c
#pragma once
int sensing_core_api_version(void);
```

Implement it to return `1`. Configure `tests/host/CMakeLists.txt` to compile `test_sensing_core.c` with `firmware/components/sensing_core/sensing_core.c`. Configure the ESP-IDF project for ESP32-S3, CSI enabled, HT20, no Wi-Fi power saving, and 921600 baud. `app_main()` logs firmware API version and role.

Use this initial ignore list:

```gitignore
/.research/
/build/
/firmware/build*/
/firmware/sdkconfig
*.jsonl
__pycache__/
```

Use this host test helper so every assertion returns a non-zero CTest result:

```c
#pragma once
#include <math.h>
#include <stdio.h>

static int test_failures;
#define TEST_FAIL(msg) do { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, msg); test_failures++; } while (0)
#define TEST_ASSERT_TRUE(value) do { if (!(value)) TEST_FAIL("expected true"); } while (0)
#define TEST_ASSERT_FALSE(value) do { if (value) TEST_FAIL("expected false"); } while (0)
#define TEST_ASSERT_EQUAL_INT(expected, actual) do { if ((expected) != (actual)) TEST_FAIL("integer mismatch"); } while (0)
#define TEST_ASSERT_FLOAT_WITHIN(delta, expected, actual) do { if (fabsf((expected) - (actual)) > (delta)) TEST_FAIL("float mismatch"); } while (0)
static int test_finish(void) { return test_failures == 0 ? 0 : 1; }
```

Use this initial host CMake structure:

```cmake
cmake_minimum_required(VERSION 3.16)
project(wifi_sensing_host_tests C)
enable_testing()

add_executable(test_sensing_core
    test_sensing_core.c
    ../../firmware/components/sensing_core/sensing_core.c)
target_include_directories(test_sensing_core PRIVATE
    ../../firmware/components/sensing_core/include)
target_link_libraries(test_sensing_core m)
add_test(NAME sensing_core COMMAND test_sensing_core)
```

- [ ] **Step 4: Verify GREEN on host and firmware build**

Run host tests, then run the reusable ESP-IDF build command. Expected: CTest passes and firmware build ends with `Project build complete`.

- [ ] **Step 5: Commit**

```powershell
git add .gitignore firmware tests/host
git commit -m "build: add ESP32-S3 firmware and host test scaffold"
```

## Task 2: CSI Frame Types, Amplitude Conversion, And Quality Gate

**Files:**
- Modify: `firmware/components/sensing_core/include/sensing_core.h`
- Modify: `firmware/components/sensing_core/sensing_core.c`
- Modify: `tests/host/test_sensing_core.c`

- [ ] **Step 1: Add failing tests for frame validation and I/Q conversion**

```c
static sensing_csi_frame_t sensing_test_frame(void)
{
    sensing_csi_frame_t frame = {
        .sequence = 1,
        .timestamp_us = 10000,
        .rssi = -50,
        .noise_floor = -95,
        .csi_len = 128,
        .first_word_invalid = false,
    };
    return frame;
}

static void test_frame_quality_gate(void)
{
    sensing_csi_frame_t frame = sensing_test_frame();
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));
    frame.first_word_invalid = true;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));
    frame.first_word_invalid = false;
    frame.csi_len = 3;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));
}

static void test_iq_amplitude(void)
{
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, sensing_iq_amplitude(3, 4));
}
```

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails because `sensing_csi_frame_t`, `sensing_frame_is_valid`, and `sensing_iq_amplitude` are undefined.

- [ ] **Step 3: Implement minimal frame types and validation**

Public types and limits:

```c
#define SENSING_MAX_CSI_BYTES 384
#define SENSING_MAX_SUBCARRIERS (SENSING_MAX_CSI_BYTES / 2)

typedef struct {
    uint32_t sequence;
    uint32_t timestamp_us;
    int8_t rssi;
    int8_t noise_floor;
    uint16_t csi_len;
    bool first_word_invalid;
    uint8_t source_mac[6];
    int8_t csi[SENSING_MAX_CSI_BYTES];
} sensing_csi_frame_t;

bool sensing_frame_is_valid(const sensing_csi_frame_t *frame);
float sensing_iq_amplitude(int8_t imaginary, int8_t real);
```

Validation accepts non-null frames with an even CSI length from 24 through `SENSING_MAX_CSI_BYTES`, a valid first word, and RSSI from -95 through -10 dBm. Amplitude uses `sqrtf(imaginary² + real²)`.

- [ ] **Step 4: Run CTest and firmware build**

Expected: all host tests pass; firmware still builds.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/sensing_core tests/host/test_sensing_core.c
git commit -m "feat: validate CSI frames and convert IQ amplitude"
```

## Task 3: Online Statistics And Robust Outlier Filtering

**Files:**
- Modify: `firmware/components/sensing_core/include/sensing_core.h`
- Modify: `firmware/components/sensing_core/sensing_core.c`
- Modify: `tests/host/test_sensing_core.c`

- [ ] **Step 1: Add failing tests for Welford statistics and Hampel rejection**

```c
static void test_online_stats(void)
{
    sensing_online_stats_t stats = {0};
    sensing_stats_push(&stats, 1.0f);
    sensing_stats_push(&stats, 2.0f);
    sensing_stats_push(&stats, 3.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, sensing_stats_mean(&stats));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, sensing_stats_variance(&stats));
}

static void test_hampel_replaces_spike(void)
{
    const float input[7] = {10, 10, 11, 80, 9, 10, 10};
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, sensing_hampel_center(input, 7, 5.0f));
}
```

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails on the new statistics APIs.

- [ ] **Step 3: Implement Welford statistics and a fixed-window Hampel center**

Use Welford's numerically stable update for count, mean, and M2. `sensing_hampel_center()` copies at most 31 values to a local array, calculates median and MAD, and replaces the center value with the median only when its deviation exceeds `threshold * 1.4826 * MAD`.

- [ ] **Step 4: Run CTest and firmware build**

Expected: all tests pass with no compiler warnings.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/sensing_core tests/host/test_sensing_core.c
git commit -m "feat: add robust online CSI statistics"
```

## Task 4: Empty-Room Calibration And Stable Subcarrier Selection

**Files:**
- Modify: `firmware/components/sensing_core/include/sensing_core.h`
- Modify: `firmware/components/sensing_core/sensing_core.c`
- Modify: `tests/host/test_sensing_core.c`

- [ ] **Step 1: Add failing deterministic calibration tests**

Create 64 synthetic subcarriers over 100 frames. Give indices `4, 8, 12, ..., 48` low coefficient of variation and all others high variation. Assert that finalization selects exactly 12 indices, keeps at least a two-index gap, stores positive baseline standard deviations, and rejects finalization before 100 valid frames.

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails because the calibration API is missing.

- [ ] **Step 3: Implement the calibration API**

```c
#define SENSING_SELECTED_SUBCARRIERS 12
#define SENSING_MIN_CALIBRATION_FRAMES 100

typedef struct {
    uint32_t valid_frames;
    sensing_online_stats_t amplitude[SENSING_MAX_SUBCARRIERS];
} sensing_calibrator_t;

typedef struct {
    uint8_t count;
    uint8_t indices[SENSING_SELECTED_SUBCARRIERS];
    float baseline_mean[SENSING_SELECTED_SUBCARRIERS];
    float baseline_stddev[SENSING_SELECTED_SUBCARRIERS];
} sensing_calibration_t;
```

`sensing_calibrator_push()` updates per-subcarrier amplitude statistics for valid frames. `sensing_calibrator_finalize()` ranks candidates by coefficient of variation, greedily selects stable indices with a minimum gap of two, floors exported standard deviation at `0.001f`, and fails unless it can select all 12.

- [ ] **Step 4: Run CTest and firmware build**

Expected: deterministic calibration tests pass and firmware builds.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/sensing_core tests/host/test_sensing_core.c
git commit -m "feat: calibrate CSI baseline and select subcarriers"
```

## Task 5: Single-Link Feature Pipeline

**Files:**
- Modify: `firmware/components/sensing_core/include/sensing_core.h`
- Modify: `firmware/components/sensing_core/sensing_core.c`
- Modify: `tests/host/test_sensing_core.c`

- [ ] **Step 1: Add failing quiet, motion, impact, and low-quality tests**

Use synthetic frames based on a fixed calibration:

```c
static void test_quiet_frames_stay_below_motion_threshold(void);
static void test_repeated_amplitude_change_raises_motion_and_presence(void);
static void test_single_large_change_raises_impact(void);
static void test_invalid_frames_reduce_quality_without_changing_features(void);
```

Assert quiet `motion_score < 0.2`, sustained change `motion_score > 0.6`, a one-frame spike `impact_score > 0.8`, and invalid input leaves motion/impact unchanged while quality declines.

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails because the pipeline APIs are missing.

- [ ] **Step 3: Implement the bounded-memory pipeline**

```c
typedef struct {
    uint32_t sequence;
    uint32_t timestamp_ms;
    float quality_score;
    float packet_rate;
    float loss_rate;
    float rssi_delta;
    float motion_score;
    float presence_score;
    float impact_score;
    float baseline_distance;
    float phase_acceleration_peak;
    uint16_t health_flags;
} sensing_feature_t;

void sensing_pipeline_init(sensing_pipeline_t *pipeline,
                           const sensing_calibration_t *calibration);
bool sensing_pipeline_push(sensing_pipeline_t *pipeline,
                           const sensing_csi_frame_t *frame);
bool sensing_pipeline_get_feature(const sensing_pipeline_t *pipeline,
                                  sensing_feature_t *feature);
```

For each valid frame, calculate normalized baseline distance across the selected subcarriers and its spatial coefficient of variation. Unwrap the phase of the first selected subcarrier and update phase velocity and acceleration. Use fixed-size fast and medium rings, Hampel-filter the current baseline distance, derive impact from the fast-window peak delta plus phase acceleration, motion from medium-window variance, and presence from persistent baseline distance plus motion. Clamp exported scores to `[0, 1]`. Do not allocate heap memory.

- [ ] **Step 4: Run CTest and firmware build**

Expected: synthetic behavior tests pass and firmware builds without warnings.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/sensing_core tests/host/test_sensing_core.c
git commit -m "feat: extract calibrated single-link sensing features"
```

## Task 6: Versioned Feature Packet And CRC

**Files:**
- Create: `firmware/components/feature_protocol/CMakeLists.txt`
- Create: `firmware/components/feature_protocol/include/feature_protocol.h`
- Create: `firmware/components/feature_protocol/feature_protocol.c`
- Create: `tests/host/test_feature_protocol.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Add failing round-trip and corruption tests**

Create a `sensing_feature_t`, encode it for node `2`, decode it, and assert values remain within quantization tolerance. Flip one payload byte and assert decode returns `FEATURE_PROTOCOL_BAD_CRC`. Change the version and assert `FEATURE_PROTOCOL_BAD_VERSION`.

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails because `feature_protocol.h` is missing.

- [ ] **Step 3: Implement a packed packet under 64 bytes**

```c
#define FEATURE_PROTOCOL_VERSION 1

typedef struct __attribute__((packed)) {
    uint8_t version;
    uint8_t node_id;
    uint16_t sequence;
    uint32_t timestamp_ms;
    uint16_t quality_q15;
    uint16_t packet_rate_q8_8;
    uint16_t loss_rate_q15;
    int16_t rssi_delta_q8_8;
    uint16_t motion_q15;
    uint16_t presence_q15;
    uint16_t impact_q15;
    uint16_t baseline_distance_q8_8;
    uint16_t phase_accel_q8_8;
    uint16_t health_flags;
    uint16_t crc16;
} feature_packet_v1_t;
```

Add a static assertion that the packet is at most 64 bytes. Use CRC-16/CCITT-FALSE over all bytes before `crc16`. Saturate values before quantization.

- [ ] **Step 4: Run CTest and firmware build**

Expected: protocol tests pass, including corrupt packet rejection.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/feature_protocol tests/host
git commit -m "feat: encode versioned sensing feature packets"
```

## Task 7: Non-Blocking CSI Queue And ESP-IDF Adapter

**Files:**
- Create: `firmware/components/csi_receiver/CMakeLists.txt`
- Create: `firmware/components/csi_receiver/include/csi_receiver.h`
- Create: `firmware/components/csi_receiver/csi_frame_queue.c`
- Create: `firmware/components/csi_receiver/csi_receiver_idf.c`
- Create: `tests/host/test_csi_receiver.c`
- Modify: `tests/host/CMakeLists.txt`

- [ ] **Step 1: Add failing queue behavior tests**

Create a queue with four slots, push sequences 1 through 5, and assert:

- push never blocks or fails;
- the overflow count becomes one;
- pop returns sequences 2, 3, 4, 5;
- popping an empty queue returns false.

- [ ] **Step 2: Run CTest and verify RED**

Expected: compilation fails because `csi_receiver.h` is missing.

- [ ] **Step 3: Implement the fixed SPSC queue and CSI callback adapter**

The public queue API is:

```c
void csi_frame_queue_init(csi_frame_queue_t *queue);
void csi_frame_queue_push_drop_oldest(csi_frame_queue_t *queue,
                                      const sensing_csi_frame_t *frame);
bool csi_frame_queue_pop(csi_frame_queue_t *queue,
                         sensing_csi_frame_t *frame);
uint32_t csi_frame_queue_overflows(const csi_frame_queue_t *queue);
```

Under ESP-IDF, register a CSI callback that validates source MAC, copies metadata and at most `SENSING_MAX_CSI_BYTES` into a stack frame, then pushes it to the queue. The callback must not log per packet, allocate memory, calculate features, or send ESP-NOW data.

- [ ] **Step 4: Run CTest and firmware build**

Expected: queue tests pass and ESP-IDF adapter builds for ESP32-S3.

- [ ] **Step 5: Commit**

```powershell
git add firmware/components/csi_receiver tests/host
git commit -m "feat: queue CSI frames outside Wi-Fi callback"
```

## Task 8: Coordinator Transmitter And Receiver Runtime

**Files:**
- Create: `firmware/components/radio_link/CMakeLists.txt`
- Create: `firmware/components/radio_link/include/radio_link.h`
- Create: `firmware/components/radio_link/radio_link.c`
- Create: `firmware/sdkconfig.coordinator`
- Create: `firmware/sdkconfig.receiver`
- Modify: `firmware/main/Kconfig.projbuild`
- Modify: `firmware/main/app_main.c`
- Modify: `firmware/sdkconfig.defaults`

- [ ] **Step 1: Add build-time role and channel configuration**

Define Kconfig choices `SENSING_ROLE_COORDINATOR` and `SENSING_ROLE_RECEIVER`, plus channel, node ID, coordinator MAC, target sensing PPS default `100`, and feature report rate default `10`.

- [ ] **Step 2: Implement the coordinator runtime**

Initialize NVS, Wi-Fi STA mode, HT20, fixed channel, no power save, and ESP-NOW. Broadcast a small sensing payload with monotonically increasing sequence every 10 ms. Log one diagnostic line per second:

```text
HEALTH,role=coordinator,tx_pps=100,send_failures=0
```

- [ ] **Step 3: Implement the receiver runtime**

Initialize the same channel and ESP-NOW settings, enable CSI, and register the queue-only callback. A processing task drains the queue, performs calibration or feature extraction, and sends a feature packet at 10 Hz. Log one diagnostic line per second:

```text
HEALTH,role=receiver,node=1,csi_pps=100,loss=0.00,quality=0.95,overflows=0
FEATURE,node=1,motion=0.10,presence=0.20,impact=0.00,baseline=0.15
```

- [ ] **Step 4: Build both roles**

Build once with coordinator defaults and once with receiver defaults by using separate build directories:

```powershell
& "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe" "$env:IDF_PATH\tools\idf.py" -B build-coordinator -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.coordinator" build
& "$env:IDF_PYTHON_ENV_PATH\Scripts\python.exe" "$env:IDF_PATH\tools\idf.py" -B build-receiver -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.receiver" build
```

Expected: both builds complete with no warnings from project sources.

- [ ] **Step 5: Commit**

```powershell
git add firmware
git commit -m "feat: add single-link ESP-NOW CSI runtime"
```

## Task 9: Serial Capture Tool And Reproducible Diagnostics

**Files:**
- Create: `tools/capture_serial.py`
- Create: `tests/python/test_capture_serial.py`
- Create: `docs/bringup/phase-1-hardware-checklist.md`

- [ ] **Step 1: Write failing parser tests with the Python standard library**

```python
class ParseHealthTests(unittest.TestCase):
    def test_parses_receiver_health_line(self):
        event = parse_line(
            "HEALTH,role=receiver,node=1,csi_pps=98,loss=0.02,"
            "quality=0.91,overflows=0"
        )
        self.assertEqual(event["type"], "HEALTH")
        self.assertEqual(event["node"], 1)
        self.assertEqual(event["csi_pps"], 98)

    def test_ignores_unstructured_log_line(self):
        self.assertIsNone(parse_line("I (123) wifi: started"))
```

- [ ] **Step 2: Run tests and verify RED**

Run:

```powershell
python -m unittest discover -s tests/python -v
```

Expected: import failure because `tools.capture_serial` does not exist.

- [ ] **Step 3: Implement parser and capture CLI**

`parse_line()` accepts only `HEALTH`, `FEATURE`, and `CALIBRATION` CSV-like records and converts integer/float values. The CLI reads a serial port at 921600 baud, writes newline-delimited JSON with a host timestamp, and prints a one-second summary. Import `serial` only inside the CLI entry point so parser tests require no third-party package.

- [ ] **Step 4: Write the hardware checklist**

The checklist records:

- coordinator and receiver MAC addresses;
- exact flash commands and ports;
- fixed channel and node spacing;
- 30-second empty calibration;
- five-minute acceptance: average CSI rate at least 80 PPS, queue overflow zero, no restart, and feature lines at 10 Hz;
- saved JSONL filename and firmware commit.

- [ ] **Step 5: Run all non-hardware verification and commit**

Run CTest, Python unittest, and both ESP-IDF role builds. Expected: all pass.

```powershell
git add tools tests/python docs/bringup
git commit -m "test: add single-link capture and bring-up workflow"
```

## Task 10: Two-Board Hardware Acceptance

**Files:**
- Modify: `docs/bringup/phase-1-hardware-checklist.md`
- Modify: `progress.md`

- [ ] **Step 1: Connect two ESP32-S3 boards and identify ports**

Run:

```powershell
Get-CimInstance Win32_SerialPort | Select-Object DeviceID,Name
```

Record both ports and board module markings. Confirm whether each board uses a PCB antenna or external antenna connector before purchasing antennas.

- [ ] **Step 2: Flash coordinator and receiver**

Flash the role-specific builds to separate ports and monitor both at 921600 baud. Expected: coordinator reports approximately 100 TX PPS; receiver completes calibration and reports at least 80 CSI PPS.

- [ ] **Step 3: Execute quiet, movement, and impact checks**

Capture at least:

- 60 seconds empty and still;
- 60 seconds hand movement through the link;
- 20 repeatable short impacts followed by recovery.

Expected: quiet motion remains low, movement raises motion/presence, impact raises impact score, and no queue overflow occurs.

- [ ] **Step 4: Record acceptance result**

Complete the checklist with measured PPS, loss, quality, overflows, logs, board markings, spacing, channel, and failures. Update `progress.md` with the result and any parameter changes.

- [ ] **Step 5: Commit verified Phase 1 baseline**

```powershell
git add docs/bringup/phase-1-hardware-checklist.md progress.md
git commit -m "test: verify single-link CSI foundation on hardware"
```

## Phase 1 Completion Gate

Phase 1 is complete only when:

- host CTest and Python tests pass;
- coordinator and receiver firmware builds pass under ESP-IDF v5.5.1;
- two real boards sustain at least 80 CSI packets/second for five minutes;
- receiver queue overflow remains zero;
- quiet, movement, and impact produce distinguishable feature traces;
- the hardware checklist records exact commit, ports, board markings, channel, spacing, and logs.

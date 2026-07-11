# Phase 1A Robust Calibration and Carrier Health Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace fragile mean/stddev CSI calibration with a bounded robust log-amplitude calibration that rejects dead, saturated, and grossly noisy carriers and chooses 12 deterministic, spectrally distributed carriers.

**Architecture:** Keep the public sensing pipeline and feature-protocol packet shape intact while changing the ephemeral calibration representation and bumping the sensing-core API version. Calibration uses fixed per-carrier log-amplitude histograms and health counters; runtime distance uses the resulting log center and robust scale. Phase 1A deliberately leaves frame-count windows, slow reference, recent SNR quality, fusion, and event semantics unchanged.

**Tech Stack:** C11, ESP-IDF v5.5.1, ESP32-S3, CMake/CTest, MinGW GCC, Python 3 unittest/pytest, ESP-NOW feature protocol v1.

---

## Scope Boundary

This plan implements only Phase 1A of:

`docs/superpowers/specs/2026-07-10-phase-1-robust-csi-feature-foundation-design.md`

In scope:

- robust log-amplitude center and scale;
- quantization-aware scale floor;
- dead, saturation, missing, and cohort-noise health gates;
- deterministic spectral distribution;
- calibration diagnostics and memory assertions;
- receiver builds and a short hardware calibration smoke test.

Out of scope:

- 20 Hz feature buckets and timestamp windows (Phase 1B);
- common-gain subtraction before standardization (Phase 1C);
- slow quiet-reference adaptation (Phase 1C);
- recent SNR/packet quality composition (Phase 1C);
- labeled task-usefulness profile generation (Phase 1D);
- any coordinator fusion or event-state change (Phase 2).

The feature protocol remains version 1 and 30 bytes. Receiver images continue to
differ only by configured node ID.

## File Map

**Modify:**

- `firmware/components/sensing_core/include/sensing_core.h`
  - calibration constants, bounded histogram state, robust baseline fields,
    health diagnostics, API version contract.
- `firmware/components/sensing_core/sensing_core.c`
  - histogram/quantile helpers, robust scale, health gates, spectral selection,
    log-amplitude runtime normalization.
- `tests/host/test_sensing_core.c`
  - all RED/GREEN tests and migrated calibration fixtures.
- `firmware/main/app_main.c`
  - append calibration health diagnostics to the existing serial line.
- `tools/capture_serial.py`
  - recognize the new numeric diagnostic names without changing required
    calibration fields.
- `tests/python/test_capture_serial.py`
  - parser regression for the extended calibration line.
- `tests/python/test_firmware_config.py`
  - static contract that receiver firmware emits every calibration-health
    field without changing role overlays.
- `docs/handoffs/current-context.md`
  - persist API version, resource use, and Phase 1A verification result.
- `docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`
  - mark only the completed Phase 1A items after verification.

**Do not modify:**

- `firmware/components/feature_protocol/**`
- `firmware/components/fusion_core/**`
- `firmware/components/event_episode/**`
- `firmware/components/event_outcome/**`
- `firmware/components/local_change/**`
- `dashboard/**`

## Reusable Commands

MinGW cannot reliably regenerate dependency files from the Chinese repository
path. Configure and run Host tests from a real detached ASCII Git worktree:

```powershell
$hostCheck = 'D:\wifi-sensing-phase1a-host'
git worktree add --detach $hostCheck HEAD
cmake -S "$hostCheck\tests\host" -B "$hostCheck\build\host" `
  -G "MinGW Makefiles"
cmake --build "$hostCheck\build\host"
ctest --test-dir "$hostCheck\build\host" --output-on-failure
```

Run only the sensing executable during RED/GREEN cycles:

```powershell
cmake --build "$hostCheck\build\host" --target test_sensing_core
& "$hostCheck\build\host\test_sensing_core.exe"
```

Configure and run the strict Host suite:

```powershell
cmake -S "$hostCheck\tests\host" -B "$hostCheck\build\host-strict" `
  -G "MinGW Makefiles" `
  -D 'CMAKE_C_FLAGS=-Wall -Wextra -Werror -pedantic'
cmake --build "$hostCheck\build\host-strict"
ctest --test-dir "$hostCheck\build\host-strict" --output-on-failure
```

Run Python tests:

```powershell
python -m pytest tests/python
```

Use a real ASCII Git worktree for ESP-IDF verification after the code is
committed. A junction or `subst` path is not accepted because IDF previously
resolved the Chinese source path during Kconfig generation.

```powershell
$check = 'D:\wifi-sensing-phase1a-idf-check'
git worktree add --detach $check HEAD

$env:IDF_PATH = 'E:\software\Espressif\frameworks\esp-idf-v5.5.1'
$env:IDF_TOOLS_PATH = 'E:\software\Espressif'
$idfPython = 'E:\software\Espressif\python_env\idf5.5_py3.11_env\Scripts\python.exe'
$fw = "$check\firmware"

& $idfPython "$env:IDF_PATH\tools\idf.py" -C $fw `
  -B "$fw\build-phase1a-coordinator" `
  -D "SDKCONFIG=$fw\build-phase1a-coordinator\sdkconfig" `
  -D "SDKCONFIG_DEFAULTS=$fw\sdkconfig.defaults;$fw\sdkconfig.coordinator" build

& $idfPython "$env:IDF_PATH\tools\idf.py" -C $fw `
  -B "$fw\build-phase1a-receiver1" `
  -D "SDKCONFIG=$fw\build-phase1a-receiver1\sdkconfig" `
  -D "SDKCONFIG_DEFAULTS=$fw\sdkconfig.defaults;$fw\sdkconfig.receiver1" build
```

Expected for both: command exits 0 and prints `Project build complete`.

## Task 1: Robust Log-Amplitude Center and Scale

**Files:**

- Modify: `tests/host/test_sensing_core.c`
- Modify: `firmware/components/sensing_core/include/sensing_core.h`
- Modify: `firmware/components/sensing_core/sensing_core.c`

- [x] **Step 1: Record the green baseline**

Run the normal Host suite and Python suite before editing production code.

Expected:

- Host: `10/10` tests pass.
- Python: `116/116` tests pass.

- [x] **Step 2: Write failing tests for robust center, outliers, and quantization floor**

Add a fixture that gives eligible carriers mostly amplitude 50, with a small
number of amplitude 10/90 outliers. Add a separate fixture with amplitudes
49/50/51. The test must exercise `sensing_calibrator_push()` and
`sensing_calibrator_finalize()`, not a test-only quantile helper.

```c
static bool calibration_contains_index(const sensing_calibration_t *calibration,
                                       uint8_t expected)
{
    for (size_t index = 0; index < calibration->count; index++) {
        if (calibration->indices[index] == expected) {
            return true;
        }
    }
    return false;
}

static void test_calibrator_uses_robust_log_scale_with_quantization_floor(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < 120; frame_index++) {
        sensing_csi_frame_t frame = sensing_calibration_frame(frame_index);
        for (size_t carrier = 0; carrier < TEST_CALIBRATION_SUBCARRIERS; carrier++) {
            if (!sensing_test_is_stable_subcarrier(carrier)) {
                continue;
            }
            const int8_t amplitude = frame_index < 3
                                         ? 10
                                         : (frame_index < 6
                                                ? 90
                                                : (int8_t)(49 + frame_index % 3));
            frame.csi[carrier * 2] = 0;
            frame.csi[carrier * 2 + 1] = amplitude;
        }
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS, calibration.count);
    for (size_t index = 0; index < calibration.count; index++) {
        TEST_ASSERT_FLOAT_WITHIN(0.06f, log1pf(50.0f),
                                 calibration.baseline_center_log[index]);
        TEST_ASSERT_TRUE(isfinite(calibration.baseline_scale_log[index]));
        TEST_ASSERT_TRUE(calibration.baseline_scale_log[index] >= 0.015f);
        TEST_ASSERT_TRUE(calibration.baseline_scale_log[index] < 0.20f);
    }
}
```

Also change the API assertion in `main()` from `2` to `3` and add:

```c
TEST_ASSERT_TRUE(sizeof(sensing_calibrator_t) < 32U * 1024U);
```

- [x] **Step 3: Run the sensing executable and verify RED**

Run the sensing-only command.

Expected: compilation fails because `baseline_center_log` and
`baseline_scale_log` do not exist, or the new API assertion fails before the
implementation is complete. This is the required RED result.

- [x] **Step 4: Add the bounded calibration representation**

Replace per-carrier Welford amplitude state with this bounded shape. Keep
`sensing_online_stats_t` because RSSI and existing public stats tests still use
it.

```c
#define SENSING_CALIBRATION_HISTOGRAM_BINS 64

typedef struct {
    uint32_t valid_frames;
    uint16_t amplitude_histogram[SENSING_MAX_SUBCARRIERS]
                                [SENSING_CALIBRATION_HISTOGRAM_BINS];
    uint16_t sample_count[SENSING_MAX_SUBCARRIERS];
    uint16_t zero_iq_count[SENSING_MAX_SUBCARRIERS];
    uint16_t saturation_count[SENSING_MAX_SUBCARRIERS];
    sensing_online_stats_t rssi;
    uint16_t observed_subcarriers;
} sensing_calibrator_t;

typedef struct {
    uint8_t count;
    uint8_t indices[SENSING_SELECTED_SUBCARRIERS];
    float baseline_center_log[SENSING_SELECTED_SUBCARRIERS];
    float baseline_scale_log[SENSING_SELECTED_SUBCARRIERS];
    float baseline_rssi;
    uint16_t healthy_candidates;
    uint16_t rejected_dead;
    uint16_t rejected_saturated;
    uint16_t rejected_noisy;
} sensing_calibration_t;
```

Histogram mapping is deterministic over the full int8 I/Q amplitude range:

```c
#define SENSING_MAX_IQ_AMPLITUDE 181.01934f
#define SENSING_MAX_LOG_AMPLITUDE 5.204113f

static float sensing_log_amplitude(int8_t imaginary, int8_t real)
{
    return log1pf(sensing_iq_amplitude(imaginary, real));
}

static size_t sensing_log_histogram_bin(float value)
{
    const float scaled = value * (float)SENSING_CALIBRATION_HISTOGRAM_BINS /
                         SENSING_MAX_LOG_AMPLITUDE;
    const size_t bin = scaled <= 0.0f ? 0U : (size_t)scaled;
    return bin >= SENSING_CALIBRATION_HISTOGRAM_BINS
               ? SENSING_CALIBRATION_HISTOGRAM_BINS - 1U
               : bin;
}
```

Implement fixed-histogram weighted quantiles for 0.25, 0.50, and 0.75, plus a
weighted median absolute deviation over the 64 bin centers. Use:

```c
scale = fmaxf(1.4826f * mad,
              fmaxf(iqr / 1.349f,
                    sensing_log_quantization_floor(center_log)));
```

`sensing_log_quantization_floor()` converts the center back with `expm1f`,
rounds it to the nearest amplitude count, and returns the positive log-space
difference to the next count. Clamp the rounded amplitude to `[1, 180]` before
calculating the difference.

All histogram and counter increments saturate at `UINT16_MAX`. A frame with a
different CSI length from the first accepted calibration frame is rejected so a
carrier's sample count cannot silently differ from `valid_frames`.

- [x] **Step 5: Migrate runtime normalization to the new log baseline**

Update calibration validation and `sensing_pipeline_raw_distance()`:

```c
const float log_amplitude =
    log1pf(sensing_iq_amplitude(frame->csi[csi_index], frame->csi[csi_index + 1]));
float signed_z_score =
    (log_amplitude - pipeline->calibration.baseline_center_log[index]) /
    pipeline->calibration.baseline_scale_log[index];
```

Keep the existing z-score clip, common-mode calculation, spatial residual,
three-frame spatial median, windows, and score thresholds unchanged in this
task. Change `sensing_core_api_version()` to return `3`.

Update `sensing_pipeline_calibration()` in the Host fixture to use:

```c
calibration.baseline_center_log[index] = log1pf(50.0f);
calibration.baseline_scale_log[index] = 0.04f;
```

Update existing baseline assertions from amplitude 50 to `log1pf(50.0f)` and
replace the old `>= 0.001f` assertion with the quantization-floor assertions.
Do not relax existing motion, presence, impact, or common-change behavioral
thresholds.

- [x] **Step 6: Run GREEN and full regression**

Run the sensing executable, then normal Host CTest.

Expected: the new tests and all existing Host tests pass. If an old diagnostic
test compares raw z-score magnitudes, update only that diagnostic magnitude to
the new log units; behavioral score bounds must remain unchanged.

- [x] **Step 7: Commit Task 1**

```powershell
git add firmware/components/sensing_core tests/host/test_sensing_core.c
git commit -m "feat: add robust log CSI calibration"
```

## Task 2: Dead, Saturated, and Noisy Carrier Gates

**Files:**

- Modify: `tests/host/test_sensing_core.c`
- Modify: `firmware/components/sensing_core/sensing_core.c`

- [x] **Step 1: Write failing carrier-health tests**

Build one 128-byte CSI fixture with exactly 15 valid candidates spread across
the carrier range, plus:

- carrier 2: `(I,Q)=(0,0)` in at least 95% of frames;
- carrier 6: either I or Q equal to `INT8_MAX` in at least 5% of frames;
- carrier 10: alternating amplitude 5 and 120;
- every other noncandidate: alternating amplitude 10 and 90.

Assert:

```c
TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 2));
TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 6));
TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 10));
TEST_ASSERT_TRUE(calibration.rejected_dead >= 1);
TEST_ASSERT_TRUE(calibration.rejected_saturated >= 1);
TEST_ASSERT_TRUE(calibration.rejected_noisy >= 1);
TEST_ASSERT_TRUE(calibration.healthy_candidates >= SENSING_SELECTED_SUBCARRIERS);
```

Add a second test with fewer than 12 healthy candidates. It must expect
`sensing_calibrator_finalize()` to return false and a fully zeroed calibration.

- [x] **Step 2: Run and verify RED**

Run the sensing executable.

Expected: at least the saturated carrier is selected or diagnostic counters do
not match because health gates are not implemented.

- [x] **Step 3: Implement health classification**

Classify every fully observed candidate in this order:

```text
missing       sample_count != valid_frames
dead          zero_iq_count / sample_count >= 0.95
              or median_log_amplitude <= log1p(2)
saturated     saturation_count / sample_count >= 0.05
noisy         robust_relative_scale > min(0.35,
                    cohort_median + 3 * 1.4826 * cohort_MAD)
healthy       none of the above
```

Calculate cohort median/MAD only from fully observed, nondead, nonsaturated
candidates. When cohort MAD is zero, use the absolute `0.35` bound instead of a
zero-width cohort boundary. `robust_relative_scale` is:

```c
scale_log / fmaxf(fabsf(center_log), 0.25f)
```

Populate each diagnostic count exactly once. Do not downgrade a saturated
carrier to merely noisy, because serial diagnostics must identify the primary
reason.

- [x] **Step 4: Run GREEN and normal Host CTest**

Expected: health tests and all Host tests pass; the calibrator remains below
32 KiB.

- [x] **Step 5: Commit Task 2**

```powershell
git add firmware/components/sensing_core/sensing_core.c tests/host/test_sensing_core.c
git commit -m "feat: reject unhealthy CSI carriers"
```

## Task 3: Spectrally Distributed Deterministic Selection

**Files:**

- Modify: `tests/host/test_sensing_core.c`
- Modify: `firmware/components/sensing_core/sensing_core.c`

- [x] **Step 1: Write a failing clustered-candidate test**

Create healthy carriers at indices `4, 6, 8, 10, 12, 14, 16, 20, 24, 32, 40,
48, 52, 56, 60`. Give the low indices slightly lower robust variation so the
old global-CV ranking clusters there.

After finalize, assert:

```c
TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS, calibration.count);
TEST_ASSERT_TRUE(calibration.indices[0] <= 8);
TEST_ASSERT_TRUE(calibration.indices[calibration.count - 1] >= 56);
for (size_t index = 1; index < calibration.count; index++) {
    TEST_ASSERT_TRUE(calibration.indices[index] > calibration.indices[index - 1]);
    TEST_ASSERT_TRUE(calibration.indices[index] - calibration.indices[index - 1] >= 2);
}
```

Finalize the same calibrator twice and assert byte-identical selected indices
and baseline values within float tolerance.

- [x] **Step 2: Run and verify RED**

Expected: the old global ranking fails the upper-range assertion or the first
new deterministic-selection assertion.

- [x] **Step 3: Implement region-first selection**

Divide `[0, observed_subcarriers)` into 12 integer regions:

```c
start = region * observed_subcarriers / SENSING_SELECTED_SUBCARRIERS;
end = (region + 1) * observed_subcarriers / SENSING_SELECTED_SUBCARRIERS;
```

First pass: select the best healthy, spacing-valid candidate in each nonempty
region. Rank by lower robust relative scale, then lower index. Phase 1A uses a
neutral task-usefulness score for every candidate.

Second pass: if fewer than 12 were selected, scan all remaining healthy
candidates by the same rank and fill while preserving minimum index distance 2.
If 12 cannot be selected, zero the output and fail calibration. Sort selected
indices ascending before copying center/scale into the calibration output.

- [x] **Step 4: Run GREEN and all Host tests**

Expected: deterministic distribution test and every existing Host test pass.

- [x] **Step 5: Commit Task 3**

```powershell
git add firmware/components/sensing_core/sensing_core.c tests/host/test_sensing_core.c
git commit -m "feat: distribute selected CSI carriers"
```

## Task 4: Calibration Diagnostics and Capture Compatibility

**Files:**

- Modify: `firmware/main/app_main.c`
- Modify: `tools/capture_serial.py`
- Modify: `tests/python/test_capture_serial.py`
- Modify: `tests/python/test_firmware_config.py`

- [x] **Step 1: Write the failing parser test**

First add a firmware-output contract test that is guaranteed to fail before the
production format changes:

```python
def test_receiver_reports_calibration_carrier_health(self):
    app_main = (ROOT / "firmware" / "main" / "app_main.c").read_text(
        encoding="utf-8"
    )
    self.assertIn(
        '",healthy=%u,dead=%u,saturated=%u,noisy=%u\\n"',
        app_main,
    )
```

Then extend the calibration parser test with the exact production line:

```python
event = parse_line(
    "CALIBRATION,node=1,status=ready,frames=3000,csi_pps=100.25,overflows=0,"
    "healthy=31,dead=4,saturated=2,noisy=7"
)
self.assertEqual(event["healthy"], 31)
self.assertEqual(event["dead"], 4)
self.assertEqual(event["saturated"], 2)
self.assertEqual(event["noisy"], 7)
```

Add `healthy`, `dead`, `saturated`, and `noisy` to `_NUMERIC_FIELDS` so later
validation code can treat them explicitly as numeric diagnostics.

- [x] **Step 2: Run and verify RED**

Run:

```powershell
python -m pytest tests/python/test_firmware_config.py `
  tests/python/test_capture_serial.py -q
```

Expected: `test_receiver_reports_calibration_carrier_health` fails because
`app_main.c` does not yet contain the four diagnostic fields.

- [x] **Step 3: Append diagnostics to the receiver calibration line**

Change the existing print format in `receiver_runtime_finish_calibration()` to:

```c
printf("CALIBRATION,node=%d,status=%s,frames=%" PRIu32
       ",csi_pps=%.2f,overflows=%" PRIu32
       ",healthy=%u,dead=%u,saturated=%u,noisy=%u\n",
       CONFIG_SENSING_NODE_ID,
       ready ? "ready" : "failed",
       frames,
       (double)packet_rate,
       overflows,
       (unsigned)calibration.healthy_candidates,
       (unsigned)calibration.rejected_dead,
       (unsigned)calibration.rejected_saturated,
       (unsigned)calibration.rejected_noisy);
```

Initialize `sensing_calibration_t calibration = {0};` so a failure before
finalize still prints deterministic zeros. Keep all existing required fields and
their order so old capture consumers remain compatible.

- [x] **Step 4: Run GREEN and Python regression**

Run the parser test and then all Python tests.

Expected: parser test passes and the complete Python count remains green.

- [x] **Step 5: Commit Task 4**

```powershell
git add firmware/main/app_main.c tools/capture_serial.py `
  tests/python/test_capture_serial.py tests/python/test_firmware_config.py
git commit -m "feat: report CSI calibration health"
```

## Task 5: Strict Verification, ESP-IDF Builds, and Documentation

**Files:**

- Modify: `docs/handoffs/current-context.md`
- Modify: `docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md`

- [x] **Step 1: Run all automated checks**

Run normal Host CTest, strict Host CTest, and all Python tests.

Expected:

- normal Host: all tests pass;
- strict Host: all tests pass with no compiler warning promoted to an error;
- Python: all tests pass;
- `git diff --check`: no output and exit 0.

- [x] **Step 2: Build coordinator and receiver 1 from the ASCII worktree**

Commit all source changes, create the detached ASCII worktree, and run the two
ESP-IDF commands in **Reusable Commands**.

Verify generated roles:

```powershell
Select-String "$fw\build-phase1a-coordinator\config\sdkconfig.h" `
  -Pattern 'CONFIG_SENSING_ROLE_(COORDINATOR|RECEIVER)'
Select-String "$fw\build-phase1a-receiver1\config\sdkconfig.h" `
  -Pattern 'CONFIG_SENSING_ROLE_(COORDINATOR|RECEIVER)'
```

Expected: coordinator has only coordinator enabled; receiver 1 has only
receiver enabled.

- [x] **Step 3: Record resource evidence**

Run:

```powershell
& $idfPython "$env:IDF_PATH\tools\idf.py" -C $fw `
  -B "$fw\build-phase1a-receiver1" size-components
Get-FileHash "$fw\build-phase1a-coordinator\wifi_sensing.bin" -Algorithm SHA256
Get-FileHash "$fw\build-phase1a-receiver1\wifi_sensing.bin" -Algorithm SHA256
```

Record binary sizes, hashes, `sizeof(sensing_calibrator_t)`, API version 3, test
counts, and commit in `docs/handoffs/current-context.md`.

- [x] **Step 4: Update the master plan honestly**

In `2026-07-10-algorithm-hardening-and-edge-ai.md`:

- mark robust MAD/IQR scaling and quantization floor complete;
- mark dead/saturated/noisy rejection and health-based spectral selection
  complete;
- keep task-usefulness profile, time normalization, common gain/SNR, and slow
  reference unchecked;
- add the parallel-read timeout to `Errors Encountered` with the successful
  smaller UTF-8 retry.

- [x] **Step 5: Commit documentation**

```powershell
git add docs/handoffs/current-context.md `
  docs/superpowers/plans/2026-07-10-algorithm-hardening-and-edge-ai.md `
  docs/superpowers/specs/2026-07-10-phase-1-robust-csi-feature-foundation-design.md `
  docs/superpowers/plans/2026-07-10-phase-1a-robust-calibration-and-carrier-health.md
git commit -m "docs: record phase 1a calibration verification"
```

- [ ] **Step 6: Run the short hardware smoke gate**

Do not flash by remembered COM number. Enumerate serial devices, read each
ESP32-S3 factory MAC, and map against:

```text
TX  28:84:85:86:64:b4
N1  e0:72:a1:d2:58:38
N2  e0:72:a1:d3:6b:dc
N3  e0:72:a1:d2:6a:ac
```

Build receiver 2 and 3 from `sdkconfig.receiver2` and
`sdkconfig.receiver3`, then flash all three receiver images. The coordinator may
retain the compatible protocol-v1 image, but flashing the verified coordinator
image keeps all four binaries tied to one commit.

With the field empty and nodes fixed:

1. reset TX, then N1/N2/N3;
2. wait through the configured 30-second calibration;
3. capture at least 120 seconds from the coordinator;
4. require one `status=ready` line per receiver;
5. require `healthy >= 12`, zero calibration overflows, no reset/crash signature,
   and continuing 10 Hz feature output.

This is a Phase 1A smoke gate, not the final 10-minute false-activity gate. Save
the capture and note any link that fails health selection before beginning Phase
1B.

## Phase 1A Completion Gate

Phase 1A is complete only when all of the following are true:

- robust outlier and quantization tests are green;
- unhealthy carriers are rejected with deterministic diagnostics;
- 12 carriers are distributed across the observed spectrum;
- calibrator state is below 32 KiB and per-frame code allocates no heap memory;
- existing motion/presence/impact behavior tests remain green;
- feature protocol v1 remains byte-compatible;
- normal/strict Host, Python, coordinator IDF, and receiver IDF checks pass;
- three receiver nodes complete empty-room calibration in the short smoke run.

Only then write the separate Phase 1B implementation plan for the 20 Hz feature
timeline.

## Error Log

| Error | Attempt | Required handling |
|---|---:|---|
| Parallel PowerShell plan-context read exceeded the wrapper timeout | 1 | Retried smaller UTF-8, non-login reads with 30-second per-command limits; all succeeded. |
| `rg` returned exit 1 when an optional `scripts`/`.github` path did not exist | 2 | Do not include optional nonexistent paths in blocking parallel commands; use explicit existing paths or normalize no-match to exit 0. |
| MinGW regenerated Host dependencies from the Chinese repository path and reported missing source/`DependInfo.cmake` files | 1 | Run Host CMake/CTest from a real detached ASCII Git worktree, matching the proven ESP-IDF path strategy. |

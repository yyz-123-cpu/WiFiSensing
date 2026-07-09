# Continuous Local Change Recovery Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace one-shot local persistent change locking with a repeatable alarm-hold-recovery-rearm lifecycle.

**Architecture:** Keep the existing 10 s local-change verification logic. Add a confirmed hold state after `LOCAL_PERSISTENT_CHANGE`, then require a short stable recovery window before emitting `RECOVERED_OR_UNCHANGED` and returning to `IDLE`.

**Tech Stack:** C11, host CTest/MinGW, ESP-IDF firmware component `local_change`, Python dashboard reducer.

---

## Files

- Modify: `firmware/components/local_change/include/local_change.h`
- Modify: `firmware/components/local_change/local_change.c`
- Modify: `tests/host/test_local_change.c`
- Verify: `tests/python/test_dashboard_state.py`
- Document: `docs/superpowers/specs/2026-06-20-continuous-local-change-recovery-design.md`
- Document: `docs/deployment/pilot-room-deployment-plan.md`

## Task 1: Failing Host Test

- [ ] **Step 1: Replace the lock-until-reinit test with repeatable recovery behavior**

In `tests/host/test_local_change.c`, replace `test_persistent_result_locks_baselines_until_reinit` with a test that:

```c
static void test_persistent_result_recovers_and_rearms(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        observation(0.10f, 0.20f, 0.20f, 1.00f);
    const local_change_observation_t recovered =
        observation(0.10f, 0.20f, 0.20f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &changed, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);

    now_ms += LOCAL_CHANGE_VERIFY_MS;
    for (size_t index = 1U; index <= 20U; index++) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier,
            &changed,
            now_ms + (uint32_t)index * 100U,
            &event));
    }

    now_ms += 2000U;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_RECOVERY_MS;
         elapsed_ms += 100U) {
        const bool emitted = local_change_update(
            &verifier, &recovered, now_ms + elapsed_ms, &event);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == LOCAL_CHANGE_RECOVERY_MS,
                              emitted);
    }
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
                          event.summary.verdict);
    TEST_ASSERT_EQUAL_INT(3, event.summary.node);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));

    now_ms += LOCAL_CHANGE_RECOVERY_MS;
    now_ms = start_candidate(&verifier, &changed, now_ms + 100U, 3U, &event);
    TEST_ASSERT_EQUAL_INT(2, event.summary.id);
    summary = finish_verification(&verifier, &changed, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(2, summary.id);
}
```

- [ ] **Step 2: Run the host test and verify RED**

Run:

```powershell
$env:Path = 'D:\vscode\mingw64\bin;' + $env:Path
gcc -std=c11 -Wall -Wextra -Ifirmware\components\local_change\include -Itests\host tests\host\test_local_change.c firmware\components\local_change\local_change.c -lm -o D:\WiFi感知\tests\host\build-mingw\test_local_change.exe
& D:\WiFi感知\tests\host\build-mingw\test_local_change.exe
```

Expected: fails because `LOCAL_CHANGE_RECOVERY_MS` and recovery/rearm behavior do not exist yet.

## Task 2: Minimal Firmware State Machine

- [ ] **Step 1: Add constants and states**

In `local_change.h` add:

```c
#define LOCAL_CHANGE_RECOVERY_MS UINT32_C(3000)
#define LOCAL_CHANGE_RECOVERY_DELTA_THRESHOLD 0.15f

typedef enum {
    LOCAL_CHANGE_IDLE = 0,
    LOCAL_CHANGE_VERIFYING,
    LOCAL_CHANGE_CONFIRMED_HOLD,
    LOCAL_CHANGE_RECOVERY_DEBOUNCE
} local_change_state_t;
```

- [ ] **Step 2: Add recovery accumulators**

In `local_change_verifier_t`, replace `baseline_locked` with recovery counters:

```c
uint32_t recovery_started_ms;
uint32_t recovery_last_update_ms;
uint32_t recovery_healthy_ms;
uint32_t recovery_low_motion_ms;
uint32_t recovery_samples;
float recovery_presence_sum;
```

- [ ] **Step 3: Keep confirmed event active after persistent verdict**

Change `local_change_complete()` so persistent verdict enters `LOCAL_CHANGE_CONFIRMED_HOLD` and keeps `active_id`, `active_node`, and frozen baseline. Non-persistent results still clear verification to `IDLE`.

- [ ] **Step 4: Add recovery debounce update**

Add a helper that watches the active node return close to frozen baseline:

```c
static bool local_change_update_confirmed(local_change_verifier_t *verifier,
                                          const local_change_observation_t *observation,
                                          uint32_t now_ms,
                                          local_change_event_t *event);
```

It should emit `LOCAL_CHANGE_EVENT_END` with `LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED` after `LOCAL_CHANGE_RECOVERY_MS`.

- [ ] **Step 5: Route new states**

Update `local_change_update()` and `local_change_state_name()` for `CONFIRMED_HOLD` and `RECOVERY_DEBOUNCE`.

## Task 3: Verification

- [ ] **Step 1: Run host local-change test**

Run the direct MinGW command from Task 1. Expected: PASS.

- [ ] **Step 2: Run host CTest if available**

Run:

```powershell
cmake --build tests\host\build-mingw
ctest --test-dir tests\host\build-mingw --output-on-failure
```

Expected: all host tests pass.

- [ ] **Step 3: Run dashboard recovery reducer tests**

Run:

```powershell
python -m unittest tests.python.test_dashboard_state
```

Expected: dashboard clears `LOCAL_PERSISTENT_CHANGE` when a recovery `LOCAL_CHANGE_END` arrives.

## Task 4: Hardware Rollout

- [ ] **Step 1: Build coordinator firmware only**

Build the coordinator image with the existing ESP-IDF workflow. Receivers do not need this change.

- [ ] **Step 2: Flash COM4 master/coordinator in the current hardware mapping**

The latest mapping says COM4 is the current master after the COM3/COM8 swap. Verify the port before flashing.

- [ ] **Step 3: PCB antenna live acceptance**

Run:

1. bottle/upright baseline;
2. first bottle topple should alarm;
3. keep bottle down, no repeated alarm spam;
4. restore bottle upright, dashboard should recover;
5. second bottle topple should alarm again without coordinator reset.


#include "event_outcome.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static event_outcome_observation_t observation(float motion,
                                               float presence,
                                               uint8_t active_nodes)
{
    event_outcome_observation_t value = {
        .motion = motion,
        .presence = presence,
        .active_nodes = active_nodes,
    };

    return value;
}

static uint32_t acquire_baseline(event_outcome_verifier_t *verifier,
                                 float presence,
                                 uint32_t start_ms)
{
    event_outcome_summary_t summary;
    const event_outcome_observation_t quiet = observation(0.10f, presence, 3U);
    uint32_t now_ms = start_ms;

    for (size_t index = 0; index < EVENT_OUTCOME_BASELINE_MIN_SAMPLES; index++) {
        TEST_ASSERT_FALSE(event_outcome_update(verifier, &quiet, now_ms, &summary));
        now_ms += 100U;
    }
    return now_ms;
}

static event_outcome_summary_t finish_verification(
    event_outcome_verifier_t *verifier,
    const event_outcome_observation_t *value,
    uint32_t start_ms)
{
    event_outcome_summary_t summary;

    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= EVENT_OUTCOME_VERIFY_MS;
         elapsed_ms += 100U) {
        const bool completed =
            event_outcome_update(verifier, value, start_ms + elapsed_ms, &summary);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == EVENT_OUTCOME_VERIFY_MS, completed);
    }
    return summary;
}

static void test_null_safety_and_ineligible_episode(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t quiet = observation(0.10f, 0.50f, 3U);

    memset(&verifier, 0xa5, sizeof(verifier));
    event_outcome_init(&verifier);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_IDLE, event_outcome_state(&verifier));
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_IDLE, event_outcome_state(NULL));
    TEST_ASSERT_EQUAL_INT(0, event_outcome_active_episode_id(&verifier));
    TEST_ASSERT_FALSE(event_outcome_update(NULL, &quiet, 0U, &summary));
    TEST_ASSERT_FALSE(event_outcome_update(&verifier, NULL, 0U, &summary));
    TEST_ASSERT_FALSE(event_outcome_update(&verifier, &quiet, 0U, NULL));
    TEST_ASSERT_FALSE(event_outcome_begin(
        NULL, 1U, 0.40f, 2000U, 3U, true, 0U));
    TEST_ASSERT_FALSE(
        event_outcome_begin(&verifier, 1U, 0.29f, 2000U, 3U, true, 0U));
    TEST_ASSERT_FALSE(
        event_outcome_begin(&verifier, 1U, 0.40f, 1400U, 3U, true, 0U));
    TEST_ASSERT_FALSE(
        event_outcome_begin(&verifier, 1U, 0.40f, 2000U, 1U, true, 0U));
    event_outcome_note_disturbance(NULL, 0U);
    event_outcome_init(NULL);
}

static void test_requires_active_local_change_evidence(void)
{
    event_outcome_verifier_t verifier;

    event_outcome_init(&verifier);

    TEST_ASSERT_FALSE(
        event_outcome_begin(&verifier, 2U, 0.40f, 2500U, 3U, false, 1000U));
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_IDLE, event_outcome_state(&verifier));
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 2U, 0.40f, 2500U, 3U, true, 1000U));
}

static void test_disturbance_holdoff_protects_baseline(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t quiet = observation(0.10f, 0.45f, 3U);
    const event_outcome_observation_t changed = observation(0.10f, 0.90f, 3U);

    event_outcome_init(&verifier);
    acquire_baseline(&verifier, 0.45f, 4000U);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_BASELINE_MIN_SAMPLES,
                          event_outcome_baseline_samples(&verifier));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f,
                             event_outcome_baseline_presence(&verifier));

    event_outcome_note_disturbance(&verifier, 6000U);
    TEST_ASSERT_FALSE(event_outcome_update(&verifier, &changed, 8900U, &summary));
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.45f,
                             event_outcome_baseline_presence(&verifier));
    TEST_ASSERT_FALSE(event_outcome_update(&verifier, &quiet, 9000U, &summary));
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_BASELINE_MIN_SAMPLES + 1U,
                          event_outcome_baseline_samples(&verifier));
}

static void test_hand_wave_recovers_or_leaves_environment_unchanged(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    event_outcome_observation_t post = observation(0.25f, 0.58f, 3U);
    uint32_t now_ms;

    event_outcome_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.55f, 4000U);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 7U, 0.40f, 3100U, 3U, true, now_ms));
    TEST_ASSERT_FALSE(
        event_outcome_begin(&verifier, 8U, 0.50f, 3100U, 3U, true, now_ms));
    summary = finish_verification(&verifier, &post, now_ms);

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_RECOVERED_OR_UNCHANGED,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_NO_PERSISTENT_CHANGE,
                          summary.reason);
    TEST_ASSERT_EQUAL_INT(7, summary.episode_id);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.03f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, summary.low_motion_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, summary.healthy_ratio);
}

static void test_bottle_fall_becomes_fall_like_outcome(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t post = observation(0.10f, 0.75f, 3U);
    uint32_t now_ms;

    event_outcome_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.47f, 4000U);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 42U, 0.36f, 2500U, 3U, true, now_ms));
    summary = finish_verification(&verifier, &post, now_ms);

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_PERSISTENT_CHANGE_AND_STILLNESS,
                          summary.reason);
    TEST_ASSERT_EQUAL_INT(42, summary.episode_id);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERIFY_MS, summary.duration_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.47f, summary.baseline_presence);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.75f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.28f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, summary.low_motion_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, summary.healthy_ratio);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_IDLE, event_outcome_state(&verifier));
}

static void test_poor_node_health_is_insufficient_evidence(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t post = observation(0.10f, 0.75f, 1U);
    uint32_t now_ms;

    event_outcome_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.47f, 4000U);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 9U, 0.40f, 2500U, 2U, true, now_ms));
    summary = finish_verification(&verifier, &post, now_ms);

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_POOR_NODE_HEALTH, summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, summary.healthy_ratio);
}

static void test_missing_baseline_is_insufficient_evidence(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t post = observation(0.10f, 0.75f, 3U);

    event_outcome_init(&verifier);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 11U, 0.40f, 2500U, 3U, true, 1000U));
    summary = finish_verification(&verifier, &post, 1000U);

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_BASELINE_NOT_READY, summary.reason);
    TEST_ASSERT_EQUAL_INT(0, summary.baseline_samples);
}

static void test_verification_completes_across_time_wrap(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t post = observation(0.10f, 0.75f, 3U);
    const uint32_t start_ms = UINT32_MAX - UINT32_C(5000);

    event_outcome_init(&verifier);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 12U, 0.40f, 2500U, 3U, true, start_ms));
    summary = finish_verification(&verifier, &post, start_ms);

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERIFY_MS, summary.duration_ms);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_BASELINE_NOT_READY, summary.reason);
}

static void test_long_update_gap_is_not_counted_as_healthy_stillness(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t post = observation(0.10f, 0.75f, 3U);
    uint32_t now_ms;

    event_outcome_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.47f, 4000U);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 13U, 0.40f, 2500U, 3U, true, now_ms));
    TEST_ASSERT_TRUE(event_outcome_update(
        &verifier, &post, now_ms + EVENT_OUTCOME_VERIFY_MS, &summary));

    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_REASON_POOR_NODE_HEALTH, summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, summary.healthy_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, summary.low_motion_ratio);
}

static void test_fall_like_outcome_keeps_baseline_frozen_until_reinitialization(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t fallen = observation(0.10f, 0.75f, 3U);
    const event_outcome_observation_t motion = observation(0.30f, 0.75f, 3U);
    const event_outcome_observation_t recovered = observation(0.10f, 0.47f, 3U);
    uint32_t now_ms;

    event_outcome_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.47f, 4000U);
    TEST_ASSERT_TRUE(
        event_outcome_begin(&verifier, 14U, 0.40f, 2500U, 3U, true, now_ms));
    summary = finish_verification(&verifier, &fallen, now_ms);
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME,
                          summary.verdict);

    now_ms += EVENT_OUTCOME_VERIFY_MS;
    for (size_t index = 1U; index <= EVENT_OUTCOME_BASELINE_WINDOW * 2U; index++) {
        TEST_ASSERT_FALSE(event_outcome_update(
            &verifier, &fallen, now_ms + (uint32_t)index * 100U, &summary));
    }
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.47f,
                             event_outcome_baseline_presence(&verifier));

    now_ms += EVENT_OUTCOME_BASELINE_WINDOW * 2U * 100U;
    TEST_ASSERT_FALSE(
        event_outcome_update(&verifier, &motion, now_ms + 100U, &summary));
    TEST_ASSERT_FALSE(event_outcome_update(
        &verifier,
        &fallen,
        now_ms + 100U + EVENT_OUTCOME_BASELINE_HOLDOFF_MS,
        &summary));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.47f,
                             event_outcome_baseline_presence(&verifier));
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_BASELINE_MIN_SAMPLES,
                          event_outcome_baseline_samples(&verifier));

    now_ms += 100U + EVENT_OUTCOME_BASELINE_HOLDOFF_MS;
    TEST_ASSERT_FALSE(
        event_outcome_update(&verifier, &motion, now_ms + 100U, &summary));
    for (size_t index = 1U; index <= EVENT_OUTCOME_BASELINE_WINDOW; index++) {
        TEST_ASSERT_FALSE(event_outcome_update(
            &verifier,
            &recovered,
            now_ms + 100U + EVENT_OUTCOME_BASELINE_HOLDOFF_MS +
                (uint32_t)index * 100U,
            &summary));
    }
    TEST_ASSERT_EQUAL_INT(EVENT_OUTCOME_BASELINE_MIN_SAMPLES,
                          event_outcome_baseline_samples(&verifier));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.47f,
                             event_outcome_baseline_presence(&verifier));
}

static void test_baseline_holdoff_handles_time_wrap(void)
{
    event_outcome_verifier_t verifier;
    event_outcome_summary_t summary;
    const event_outcome_observation_t motion = observation(0.30f, 0.47f, 3U);
    const event_outcome_observation_t recovered = observation(0.10f, 0.47f, 3U);
    const uint32_t start_ms = UINT32_MAX - UINT32_C(1000);

    event_outcome_init(&verifier);
    TEST_ASSERT_FALSE(
        event_outcome_update(&verifier, &motion, start_ms, &summary));
    TEST_ASSERT_FALSE(event_outcome_update(
        &verifier,
        &recovered,
        start_ms + EVENT_OUTCOME_BASELINE_HOLDOFF_MS,
        &summary));
    TEST_ASSERT_EQUAL_INT(1,
                          event_outcome_baseline_samples(&verifier));
}

int main(void)
{
    test_null_safety_and_ineligible_episode();
    test_requires_active_local_change_evidence();
    test_disturbance_holdoff_protects_baseline();
    test_hand_wave_recovers_or_leaves_environment_unchanged();
    test_bottle_fall_becomes_fall_like_outcome();
    test_poor_node_health_is_insufficient_evidence();
    test_missing_baseline_is_insufficient_evidence();
    test_verification_completes_across_time_wrap();
    test_long_update_gap_is_not_counted_as_healthy_stillness();
    test_fall_like_outcome_keeps_baseline_frozen_until_reinitialization();
    test_baseline_holdoff_handles_time_wrap();

    return test_finish();
}

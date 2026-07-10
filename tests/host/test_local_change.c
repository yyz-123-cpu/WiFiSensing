#include "local_change.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static local_change_observation_t observation(float motion,
                                              float node_1_presence,
                                              float node_2_presence,
                                              float node_3_presence)
{
    local_change_observation_t value = {
        .motion = motion,
        .node_presence = {
            node_1_presence,
            node_2_presence,
            node_3_presence,
        },
        .node_active = {true, true, true},
    };

    return value;
}

static local_change_observation_t with_impact_context(
    local_change_observation_t value)
{
    value.impact_context = true;
    return value;
}

static uint32_t acquire_baseline(local_change_verifier_t *verifier,
                                 float node_1_presence,
                                 float node_2_presence,
                                 float node_3_presence,
                                 uint32_t start_ms)
{
    local_change_event_t event;
    const local_change_observation_t quiet =
        observation(0.10f,
                    node_1_presence,
                    node_2_presence,
                    node_3_presence);
    uint32_t now_ms = start_ms;

    for (size_t index = 0; index < LOCAL_CHANGE_BASELINE_MIN_SAMPLES; index++) {
        TEST_ASSERT_FALSE(
            local_change_update(verifier, &quiet, now_ms, &event));
        now_ms += 100U;
    }
    return now_ms;
}

static uint32_t start_candidate(local_change_verifier_t *verifier,
                                const local_change_observation_t *changed,
                                uint32_t start_ms,
                                uint8_t expected_node,
                                local_change_event_t *event)
{
    TEST_ASSERT_FALSE(
        local_change_update(verifier, changed, start_ms, event));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(verifier));

    for (uint32_t elapsed_ms = 100U;
         elapsed_ms < LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS;
         elapsed_ms += 100U) {
        TEST_ASSERT_FALSE(local_change_update(
            verifier, changed, start_ms + elapsed_ms, event));
    }

    const uint32_t verifying_ms =
        start_ms + LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS;
    TEST_ASSERT_TRUE(
        local_change_update(verifier, changed, verifying_ms, event));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_START, event->type);
    TEST_ASSERT_EQUAL_INT(expected_node, event->summary.node);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERIFYING,
                          local_change_state(verifier));
    TEST_ASSERT_TRUE(local_change_active_id(verifier) > 0U);
    TEST_ASSERT_EQUAL_INT(expected_node,
                          local_change_active_node(verifier));
    return verifying_ms;
}

static local_change_summary_t finish_verification(
    local_change_verifier_t *verifier,
    const local_change_observation_t *value,
    uint32_t start_ms)
{
    local_change_event_t event;

    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_VERIFY_MS;
         elapsed_ms += 100U) {
        const bool emitted =
            local_change_update(verifier, value, start_ms + elapsed_ms, &event);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == LOCAL_CHANGE_VERIFY_MS, emitted);
    }
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    return event.summary;
}

static local_change_summary_t finish_verification_with_borderline_topple(
    local_change_verifier_t *verifier,
    uint32_t start_ms)
{
    local_change_event_t event;

    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_VERIFY_MS;
         elapsed_ms += 100U) {
        const bool high_sample =
            ((elapsed_ms / 100U) % 2U) == 0U;
        const local_change_observation_t value =
            observation(0.10f, 0.21f, high_sample ? 0.80f : 0.42f, 0.21f);
        const bool emitted =
            local_change_update(verifier, &value, start_ms + elapsed_ms, &event);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == LOCAL_CHANGE_VERIFY_MS, emitted);
    }
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    return event.summary;
}

static void test_single_node_persistent_change_is_detected(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.70f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);

    TEST_ASSERT_EQUAL_INT(1, event.summary.id);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_NONE, event.summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_COLLECTING,
                          event.summary.reason);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_BASELINE_MIN_SAMPLES,
                          event.summary.baseline_samples);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.20f,
                             event.summary.baseline_presence);
    TEST_ASSERT_TRUE(event.summary.scene_occupied_before);

    summary = finish_verification(&verifier, &changed, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(
        LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS,
        summary.reason);
    TEST_ASSERT_EQUAL_INT(1, summary.id);
    TEST_ASSERT_EQUAL_INT(3, summary.node);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERIFY_MS, summary.duration_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.80f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.persistent_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.low_motion_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.healthy_ratio);
    TEST_ASSERT_TRUE(summary.impact_context);
    TEST_ASSERT_TRUE(summary.scene_occupied_before);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_CONFIRMED_HOLD,
                          local_change_state(&verifier));
    TEST_ASSERT_EQUAL_INT(3, local_change_active_node(&verifier));
}

static void test_static_persistent_change_without_impact_rebases_empty_scene(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        observation(0.10f, 0.20f, 0.20f, 1.00f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &changed, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_FALSE(summary.impact_context);
    TEST_ASSERT_FALSE(summary.scene_occupied_before);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));

    now_ms += LOCAL_CHANGE_VERIFY_MS;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS + 1000U;
         elapsed_ms += 100U) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier, &changed, now_ms + elapsed_ms, &event));
        TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
    }
}

static void test_impact_persistent_change_rebases_when_scene_was_empty(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    const local_change_observation_t still_changed =
        observation(0.10f, 0.20f, 0.20f, 1.00f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);

    TEST_ASSERT_TRUE(event.summary.impact_context);
    TEST_ASSERT_FALSE(event.summary.scene_occupied_before);

    summary = finish_verification(&verifier, &still_changed, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_TRUE(summary.impact_context);
    TEST_ASSERT_FALSE(summary.scene_occupied_before);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));

    now_ms += LOCAL_CHANGE_VERIFY_MS;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS + 1000U;
         elapsed_ms += 100U) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier, &still_changed, now_ms + elapsed_ms, &event));
        TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
    }
}

static void test_impact_drop_from_existing_object_is_detected(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t dropped =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 0.20f));
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.82f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &dropped, now_ms, 2U, &event);

    TEST_ASSERT_TRUE(event.summary.impact_context);
    TEST_ASSERT_TRUE(event.summary.scene_occupied_before);

    summary = finish_verification(&verifier, &dropped, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(
        LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS,
        summary.reason);
    TEST_ASSERT_EQUAL_INT(2, summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.20f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.62f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.persistent_ratio);
    TEST_ASSERT_TRUE(summary.impact_context);
    TEST_ASSERT_TRUE(summary.scene_occupied_before);
    TEST_ASSERT_TRUE(local_change_summary_is_object_topple_candidate(&summary));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_CONFIRMED_HOLD,
                          local_change_state(&verifier));
    TEST_ASSERT_EQUAL_INT(2, local_change_active_node(&verifier));
}

static void test_moderate_impact_drop_from_existing_object_rebases_without_alarm(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t shifted =
        with_impact_context(observation(0.10f, 0.20f, 0.26f, 0.20f));
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.80f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &shifted, now_ms, 2U, &event);

    TEST_ASSERT_TRUE(event.summary.impact_context);
    TEST_ASSERT_TRUE(event.summary.scene_occupied_before);

    summary = finish_verification(&verifier, &shifted, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(2, summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.26f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -0.54f, summary.presence_delta);
    TEST_ASSERT_TRUE(summary.impact_context);
    TEST_ASSERT_TRUE(summary.scene_occupied_before);
    TEST_ASSERT_FALSE(local_change_summary_is_object_topple_candidate(&summary));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
}

static void test_topple_after_recent_stable_link_occupancy_is_detected(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t upright =
        observation(0.10f, 0.27f, 0.55f, 0.21f);
    const local_change_observation_t toppled =
        with_impact_context(observation(0.10f, 0.64f, 0.17f, 0.27f));
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.27f, 0.17f, 0.21f, 0U);

    for (uint32_t elapsed_ms = 100U; elapsed_ms <= 2000U; elapsed_ms += 100U) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier, &upright, now_ms + elapsed_ms, &event));
        TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
    }
    now_ms += 2000U;

    now_ms = start_candidate(&verifier, &toppled, now_ms, 1U, &event);
    TEST_ASSERT_TRUE(event.summary.impact_context);
    TEST_ASSERT_TRUE(event.summary.scene_occupied_before);

    summary = finish_verification(&verifier, &toppled, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(1, summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.64f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.37f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.persistent_ratio);
    TEST_ASSERT_TRUE(summary.impact_context);
    TEST_ASSERT_TRUE(summary.scene_occupied_before);
    TEST_ASSERT_TRUE(local_change_summary_is_object_topple_candidate(&summary));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_CONFIRMED_HOLD,
                          local_change_state(&verifier));
    TEST_ASSERT_EQUAL_INT(1, local_change_active_node(&verifier));
}

static void test_strong_still_borderline_topple_is_detected(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        observation(0.10f, 0.21f, 0.80f, 0.21f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.21f, 0.21f, 0.21f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 2U, &event);
    summary = finish_verification_with_borderline_topple(&verifier, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(
        LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS,
        summary.reason);
    TEST_ASSERT_EQUAL_INT(2, summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.61f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.40f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.50f, summary.persistent_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.low_motion_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.healthy_ratio);
}

static void test_transient_change_recovers(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    const local_change_observation_t recovered =
        observation(0.10f, 0.20f, 0.20f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.70f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &recovered, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
                          summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.20f, summary.post_presence_avg);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.00f, summary.presence_delta);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.00f, summary.persistent_ratio);
}

static void test_high_motion_prevents_persistent_verdict(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    const local_change_observation_t moving =
        observation(0.30f, 0.20f, 0.20f, 1.00f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &moving, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
                          summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.00f, summary.low_motion_ratio);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.00f, summary.persistent_ratio);
}

static void test_unhealthy_candidate_and_long_gap_are_insufficient(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    const local_change_observation_t changed =
        observation(0.10f, 0.20f, 0.20f, 1.00f);
    local_change_observation_t unhealthy = changed;
    local_change_summary_t summary;
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    unhealthy.node_active[2] = false;
    summary = finish_verification(&verifier, &unhealthy, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE,
                          summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_POOR_NODE_HEALTH,
                          summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.00f, summary.healthy_ratio);

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    TEST_ASSERT_TRUE(local_change_update(
        &verifier, &changed, now_ms + LOCAL_CHANGE_VERIFY_MS, &event));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE,
                          event.summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_POOR_NODE_HEALTH,
                          event.summary.reason);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.00f, event.summary.healthy_ratio);
}

static void test_simultaneous_candidates_choose_largest_delta(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    const local_change_observation_t changed =
        observation(0.10f, 0.70f, 0.95f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);
    start_candidate(&verifier, &changed, now_ms, 2U, &event);

    TEST_ASSERT_EQUAL_INT(2, event.summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.20f,
                             event.summary.baseline_presence);
}

static void test_persistent_result_recovers_and_rearms(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    const local_change_observation_t recovered =
        observation(0.10f, 0.20f, 0.20f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.70f, 0.20f, 0.20f, 0U);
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
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          local_change_latest(&verifier)->verdict);

    now_ms += 2000U;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_RECOVERY_MS;
         elapsed_ms += 100U) {
        const bool emitted = local_change_update(
            &verifier, &recovered, now_ms + elapsed_ms, &event);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == LOCAL_CHANGE_RECOVERY_MS, emitted);
    }
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
                          event.summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
                          event.summary.reason);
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

static void test_recovery_rebases_static_scene_before_rearming(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t toppled =
        with_impact_context(observation(0.10f, 0.20f, 0.20f, 1.00f));
    const local_change_observation_t upright_shifted =
        observation(0.10f, 0.78f, 0.20f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.70f, 0.20f, 0.20f, 0U);
    now_ms = start_candidate(&verifier, &toppled, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &toppled, now_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);

    now_ms += LOCAL_CHANGE_VERIFY_MS;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_RECOVERY_MS;
         elapsed_ms += 100U) {
        const bool emitted = local_change_update(
            &verifier, &upright_shifted, now_ms + elapsed_ms, &event);
        TEST_ASSERT_EQUAL_INT(elapsed_ms == LOCAL_CHANGE_RECOVERY_MS, emitted);
    }
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_EVENT_END, event.type);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
                          event.summary.verdict);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));

    now_ms += LOCAL_CHANGE_RECOVERY_MS;
    for (uint32_t elapsed_ms = 100U;
         elapsed_ms <= LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS + 1000U;
         elapsed_ms += 100U) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier, &upright_shifted, now_ms + elapsed_ms, &event));
        TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
    }
}

static void test_elapsed_time_survives_uint32_wrap(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    local_change_summary_t summary;
    const local_change_observation_t changed =
        observation(0.10f, 0.20f, 0.20f, 1.00f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(
        &verifier, 0.20f, 0.20f, 0.20f, UINT32_MAX - UINT32_C(3000));
    now_ms = start_candidate(&verifier, &changed, now_ms, 3U, &event);
    summary = finish_verification(&verifier, &changed, now_ms);

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERIFY_MS, summary.duration_ms);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
                          summary.verdict);
}

static void test_gradual_persistent_change_does_not_contaminate_baseline(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    uint32_t now_ms;
    bool started = false;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.20f, 0.20f, 0.20f, 0U);

    for (size_t step = 1U; step <= 800U; step++) {
        const float node_3_presence = 0.20f + 0.001f * (float)step;
        const local_change_observation_t gradual =
            observation(0.10f, 0.20f, 0.20f, node_3_presence);

        if (local_change_update(&verifier, &gradual, now_ms, &event) &&
            event.type == LOCAL_CHANGE_EVENT_START) {
            started = true;
            break;
        }
        now_ms += 100U;
    }

    TEST_ASSERT_TRUE(started);
    TEST_ASSERT_EQUAL_INT(3, event.summary.node);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.20f, event.summary.baseline_presence);
}

static void test_high_baseline_node_is_not_a_candidate(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    const local_change_observation_t saturated =
        observation(0.10f, 1.00f, 0.20f, 0.20f);
    uint32_t now_ms;

    local_change_init(&verifier);
    now_ms = acquire_baseline(&verifier, 0.53f, 0.20f, 0.20f, 0U);

    for (size_t index = 0U; index < 20U; index++) {
        TEST_ASSERT_FALSE(local_change_update(
            &verifier,
            &saturated,
            now_ms + (uint32_t)index * 100U,
            &event));
    }

    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(&verifier));
    TEST_ASSERT_EQUAL_INT(0, local_change_active_node(&verifier));
}

static void test_null_safety(void)
{
    local_change_verifier_t verifier;
    local_change_event_t event;
    const local_change_observation_t quiet =
        observation(0.10f, 0.20f, 0.20f, 0.20f);

    memset(&verifier, 0xa5, sizeof(verifier));
    local_change_init(&verifier);
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_IDLE, local_change_state(NULL));
    TEST_ASSERT_EQUAL_INT(0, local_change_active_id(NULL));
    TEST_ASSERT_EQUAL_INT(0, local_change_active_node(NULL));
    TEST_ASSERT_EQUAL_INT(LOCAL_CHANGE_VERDICT_NONE,
                          local_change_latest(NULL)->verdict);
    TEST_ASSERT_FALSE(local_change_update(NULL, &quiet, 0U, &event));
    TEST_ASSERT_FALSE(local_change_update(&verifier, NULL, 0U, &event));
    TEST_ASSERT_FALSE(local_change_update(&verifier, &quiet, 0U, NULL));
    local_change_init(NULL);
}

static void test_names_are_stable(void)
{
    TEST_ASSERT_TRUE(strcmp("IDLE", local_change_state_name(LOCAL_CHANGE_IDLE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("VERIFYING", local_change_state_name(LOCAL_CHANGE_VERIFYING)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("CONFIRMED_HOLD",
               local_change_state_name(LOCAL_CHANGE_CONFIRMED_HOLD)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("RECOVERY_DEBOUNCE",
               local_change_state_name(LOCAL_CHANGE_RECOVERY_DEBOUNCE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("LOCAL_PERSISTENT_CHANGE",
               local_change_verdict_name(
                   LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("RECOVERED_OR_UNCHANGED",
               local_change_verdict_name(
                   LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("INSUFFICIENT_EVIDENCE",
               local_change_verdict_name(
                   LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("NONE", local_change_verdict_name(LOCAL_CHANGE_VERDICT_NONE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("PERSISTENT_NODE_CHANGE_AND_STILLNESS",
               local_change_reason_name(
                   LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("NO_PERSISTENT_CHANGE",
               local_change_reason_name(
                   LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("POOR_NODE_HEALTH",
               local_change_reason_name(LOCAL_CHANGE_REASON_POOR_NODE_HEALTH)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("BASELINE_NOT_READY",
               local_change_reason_name(LOCAL_CHANGE_REASON_BASELINE_NOT_READY)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("COLLECTING",
               local_change_reason_name(LOCAL_CHANGE_REASON_COLLECTING)) == 0);
    TEST_ASSERT_TRUE(
        strcmp("NONE", local_change_reason_name(LOCAL_CHANGE_REASON_NONE)) == 0);
}

int main(void)
{
    test_single_node_persistent_change_is_detected();
    test_static_persistent_change_without_impact_rebases_empty_scene();
    test_impact_persistent_change_rebases_when_scene_was_empty();
    test_impact_drop_from_existing_object_is_detected();
    test_moderate_impact_drop_from_existing_object_rebases_without_alarm();
    test_topple_after_recent_stable_link_occupancy_is_detected();
    test_strong_still_borderline_topple_is_detected();
    test_transient_change_recovers();
    test_high_motion_prevents_persistent_verdict();
    test_unhealthy_candidate_and_long_gap_are_insufficient();
    test_simultaneous_candidates_choose_largest_delta();
    test_persistent_result_recovers_and_rearms();
    test_recovery_rebases_static_scene_before_rearming();
    test_elapsed_time_survives_uint32_wrap();
    test_gradual_persistent_change_does_not_contaminate_baseline();
    test_high_baseline_node_is_not_a_candidate();
    test_null_safety();
    test_names_are_stable();

    return test_finish();
}

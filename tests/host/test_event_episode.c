#include "event_episode.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static event_episode_observation_t observation(float motion,
                                               float impact,
                                               uint8_t impact_nodes)
{
    event_episode_observation_t value = {
        .motion = motion,
        .impact = impact,
        .impact_nodes = impact_nodes,
        .active_nodes = 3U,
    };

    return value;
}

static void set_nodes(event_episode_observation_t *value,
                      float motion_1,
                      float impact_1,
                      float motion_2,
                      float impact_2,
                      float motion_3,
                      float impact_3)
{
    value->node_motion[0] = motion_1;
    value->node_impact[0] = impact_1;
    value->node_motion[1] = motion_2;
    value->node_impact[1] = impact_2;
    value->node_motion[2] = motion_3;
    value->node_impact[2] = impact_3;
}

static void test_init_null_safety_and_quiet_observations(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    const event_episode_observation_t quiet = observation(0.1f, 0.1f, 0U);

    memset(&tracker, 0xa5, sizeof(tracker));
    event_episode_init(&tracker);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_IDLE, event_episode_state(&tracker));
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_IDLE, event_episode_state(NULL));
    TEST_ASSERT_FALSE(event_episode_update(NULL, &quiet, 0U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, NULL, 0U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, 0U, NULL));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, 1000U, &summary));
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_IDLE, event_episode_state(&tracker));
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_NONE,
                          event_episode_latest(&tracker)->verdict);
    event_episode_init(NULL);
}

static void test_motion_peak_before_impact_remains_unknown(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t value;

    event_episode_init(&tracker);

    value = observation(0.25f, 0.10f, 0U);
    set_nodes(&value, 0.40f, 0.20f, 0.25f, 0.10f, 0.30f, 0.15f);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1000U, &summary));
    TEST_ASSERT_EQUAL_INT(1, event_episode_active_id(&tracker));

    value = observation(0.32f, 0.20f, 0U);
    set_nodes(&value, 0.60f, 0.30f, 0.30f, 0.20f, 0.40f, 0.25f);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1100U, &summary));

    value = observation(0.28f, 0.79f, 3U);
    set_nodes(&value, 0.67f, 1.00f, 0.20f, 1.00f, 0.23f, 0.63f);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1700U, &summary));

    value = observation(0.10f, 0.10f, 0U);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1800U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &value, 2500U, &summary));

    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_UNKNOWN, summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE, summary.reason);
    TEST_ASSERT_EQUAL_INT(-600, summary.peak_delta_ms);
    TEST_ASSERT_EQUAL_INT(3, summary.max_impact_nodes);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_CLOSE_QUIET, summary.close_reason);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.67f, summary.node_motion_peak[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.00f, summary.node_impact_peak[1]);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_IDLE, event_episode_state(&tracker));
    TEST_ASSERT_EQUAL_INT(0, event_episode_active_id(&tracker));
}

static void test_impact_peak_before_motion_remains_unknown(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t value;

    event_episode_init(&tracker);

    value = observation(0.20f, 0.80f, 3U);
    set_nodes(&value, 0.40f, 0.90f, 0.35f, 0.70f, 0.30f, 0.80f);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1000U, &summary));

    value = observation(0.60f, 0.30f, 0U);
    set_nodes(&value, 0.70f, 0.40f, 0.60f, 0.30f, 0.50f, 0.35f);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1500U, &summary));

    value = observation(0.10f, 0.10f, 0U);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1600U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &value, 2300U, &summary));

    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_UNKNOWN, summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE, summary.reason);
    TEST_ASSERT_EQUAL_INT(500, summary.peak_delta_ms);
    TEST_ASSERT_TRUE(summary.node_ratio_median >= 0.55f);
}

static void test_impact_without_motion_is_unknown(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t impact = observation(0.00f, 0.80f, 3U);
    event_episode_observation_t quiet = observation(0.00f, 0.10f, 0U);

    set_nodes(&impact, 0.00f, 0.90f, 0.00f, 0.80f, 0.00f, 0.70f);
    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &impact, 1000U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, 1100U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &quiet, 1800U, &summary));

    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_UNKNOWN, summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE, summary.reason);
}

static void test_peak_order_is_correct_across_time_wrap(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t motion = observation(0.40f, 0.10f, 0U);
    event_episode_observation_t impact = observation(0.20f, 0.80f, 3U);
    event_episode_observation_t quiet = observation(0.10f, 0.10f, 0U);
    const uint32_t start = UINT32_MAX - UINT32_C(300);

    set_nodes(&motion, 0.50f, 0.10f, 0.40f, 0.10f, 0.30f, 0.10f);
    set_nodes(&impact, 0.30f, 0.80f, 0.20f, 0.70f, 0.20f, 0.60f);
    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, start, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &impact, start + 400U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, start + 500U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &quiet, start + 1200U, &summary));

    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_UNKNOWN, summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE, summary.reason);
    TEST_ASSERT_EQUAL_INT(-400, summary.peak_delta_ms);
}

static void test_ambiguous_episode_closes_at_maximum_duration(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t value = observation(0.25f, 0.10f, 0U);

    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &value, 1000U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &value, 6000U, &summary));
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_VERDICT_UNKNOWN, summary.verdict);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_REASON_NO_IMPACT_CONSENSUS, summary.reason);
    TEST_ASSERT_EQUAL_INT(EVENT_EPISODE_CLOSE_MAX_DURATION, summary.close_reason);
    TEST_ASSERT_EQUAL_INT(5000, summary.duration_ms);
}

static void test_motion_duration_is_longest_continuous_run(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t motion = observation(0.25f, 0.10f, 0U);
    event_episode_observation_t quiet = observation(0.10f, 0.10f, 0U);

    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, 1000U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, 1200U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, 1300U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, 1400U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, 1500U, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, 1600U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &quiet, 2300U, &summary));

    TEST_ASSERT_EQUAL_INT(200, summary.motion_duration_ms);
}

static void test_long_gap_does_not_create_continuous_motion(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t motion = observation(0.40f, 0.10f, 0U);
    event_episode_observation_t motion_impact = observation(0.40f, 0.80f, 3U);

    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &motion, 1000U, &summary));
    TEST_ASSERT_TRUE(
        event_episode_update(&tracker, &motion_impact, 6000U, &summary));

    TEST_ASSERT_EQUAL_INT(0, summary.motion_duration_ms);
    TEST_ASSERT_EQUAL_INT(3, summary.max_impact_nodes);
}

static void test_time_wrap_closes_quiet_episode(void)
{
    event_episode_tracker_t tracker;
    event_episode_summary_t summary;
    event_episode_observation_t active = observation(0.25f, 0.10f, 0U);
    event_episode_observation_t quiet = observation(0.10f, 0.10f, 0U);
    const uint32_t start = UINT32_MAX - UINT32_C(300);

    event_episode_init(&tracker);
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &active, start, &summary));
    TEST_ASSERT_FALSE(event_episode_update(&tracker, &quiet, start + 100U, &summary));
    TEST_ASSERT_TRUE(event_episode_update(&tracker, &quiet, start + 800U, &summary));
    TEST_ASSERT_EQUAL_INT(800, summary.duration_ms);
}

int main(void)
{
    test_init_null_safety_and_quiet_observations();
    test_motion_peak_before_impact_remains_unknown();
    test_impact_peak_before_motion_remains_unknown();
    test_impact_without_motion_is_unknown();
    test_peak_order_is_correct_across_time_wrap();
    test_ambiguous_episode_closes_at_maximum_duration();
    test_motion_duration_is_longest_continuous_run();
    test_long_gap_does_not_create_continuous_motion();
    test_time_wrap_closes_quiet_episode();

    return test_finish();
}

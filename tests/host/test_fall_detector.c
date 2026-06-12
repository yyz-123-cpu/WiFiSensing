#include "fall_detector.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static fall_observation_t observation(float motion,
                                      float presence,
                                      uint8_t impact_nodes,
                                      uint8_t active_nodes)
{
    fall_observation_t value = {
        .motion = motion,
        .presence = presence,
        .impact_nodes = impact_nodes,
        .active_nodes = active_nodes,
        .degraded = active_nodes < 3U,
    };

    return value;
}

static fall_state_t update(fall_detector_t *detector,
                           uint32_t now_ms,
                           float motion,
                           float presence,
                           uint8_t impact_nodes,
                           uint8_t active_nodes)
{
    const fall_observation_t value =
        observation(motion, presence, impact_nodes, active_nodes);

    return fall_detector_update(detector, &value, now_ms);
}

static void confirm_impact(fall_detector_t *detector, uint32_t start_ms)
{
    TEST_ASSERT_EQUAL_INT(FALL_STATE_IMPACT_CANDIDATE,
                          update(detector, start_ms, 0.8f, 0.8f, 2, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(detector, start_ms + 100U, 0.1f, 0.8f, 2, 3));
}

static void test_init_null_safety_and_single_node_impact(void)
{
    fall_detector_t detector;
    const fall_observation_t value = observation(0.1f, 0.8f, 2, 3);

    memset(&detector, 0xa5, sizeof(detector));
    fall_detector_init(&detector);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL, fall_detector_state(&detector));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 0, 0.8f, 0.8f, 1, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 100, 0.8f, 0.8f, 3, 1));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL, fall_detector_update(NULL, &value, 0));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL, fall_detector_update(&detector, NULL, 0));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL, fall_detector_state(NULL));
    fall_detector_init(NULL);
    fall_detector_reset(NULL);
}

static void test_two_consecutive_buckets_confirm_impact(void)
{
    fall_detector_t detector;

    fall_detector_init(&detector);
    confirm_impact(&detector, 1000);
}

static void test_candidate_expires_without_confirmation(void)
{
    fall_detector_t detector;

    fall_detector_init(&detector);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_IMPACT_CANDIDATE,
                          update(&detector, 1000, 0.8f, 0.8f, 2, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_IMPACT_CANDIDATE,
                          update(&detector, 1500, 0.1f, 0.8f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 1501, 0.1f, 0.8f, 0, 3));
}

static void test_recovery_presence_loss_and_node_loss_cancel_verification(void)
{
    fall_detector_t detector;

    fall_detector_init(&detector);
    confirm_impact(&detector, 1000);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 1200, 0.30f, 0.8f, 0, 3));

    confirm_impact(&detector, 2000);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 2200, 0.1f, 0.49f, 0, 3));

    confirm_impact(&detector, 3000);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL,
                          update(&detector, 3200, 0.1f, 0.8f, 0, 1));
}

static void test_continuous_still_presence_reaches_suspected_fall(void)
{
    fall_detector_t detector;

    fall_detector_init(&detector);
    confirm_impact(&detector, 1000);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(&detector, 11099, 0.19f, 0.5f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_FALL_SUSPECTED,
                          update(&detector, 11100, 0.19f, 0.5f, 0, 3));
}

static void test_moderate_motion_resets_stillness_timer(void)
{
    fall_detector_t detector;

    fall_detector_init(&detector);
    confirm_impact(&detector, 1000);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(&detector, 5000, 0.25f, 0.8f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(&detector, 5300, 0.25f, 0.8f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(&detector, 5301, 0.1f, 0.8f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_POST_IMPACT_VERIFY,
                          update(&detector, 15300, 0.1f, 0.8f, 0, 3));
    TEST_ASSERT_EQUAL_INT(FALL_STATE_FALL_SUSPECTED,
                          update(&detector, 15301, 0.1f, 0.8f, 0, 3));
}

static void test_manual_reset_and_time_wrap(void)
{
    fall_detector_t detector;
    const uint32_t start = UINT32_MAX - UINT32_C(200);

    fall_detector_init(&detector);
    confirm_impact(&detector, start);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_FALL_SUSPECTED,
                          update(&detector, start + UINT32_C(10100), 0.1f, 0.8f, 0, 3));
    fall_detector_reset(&detector);
    TEST_ASSERT_EQUAL_INT(FALL_STATE_NORMAL, fall_detector_state(&detector));
}

int main(void)
{
    test_init_null_safety_and_single_node_impact();
    test_two_consecutive_buckets_confirm_impact();
    test_candidate_expires_without_confirmation();
    test_recovery_presence_loss_and_node_loss_cancel_verification();
    test_continuous_still_presence_reaches_suspected_fall();
    test_moderate_motion_resets_stillness_timer();
    test_manual_reset_and_time_wrap();

    return test_finish();
}

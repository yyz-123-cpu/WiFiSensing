#include "sensing_core.h"
#include "test_common.h"

#include <stdint.h>

static sensing_csi_frame_t sensing_test_frame(void)
{
    sensing_csi_frame_t frame = {0};

    frame.rssi = -50;
    frame.csi_len = 24;
    return frame;
}

static void test_online_stats(void)
{
    sensing_online_stats_t stats = {0};

    sensing_stats_push(NULL, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_stats_mean(NULL));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_stats_variance(NULL));

    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_stats_mean(&stats));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_stats_variance(&stats));

    sensing_stats_push(&stats, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, sensing_stats_mean(&stats));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_stats_variance(&stats));

    sensing_stats_push(&stats, 2.0f);
    TEST_ASSERT_EQUAL_INT(2, stats.count);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.5f, sensing_stats_mean(&stats));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, sensing_stats_variance(&stats));

    sensing_stats_push(&stats, 3.0f);
    TEST_ASSERT_EQUAL_INT(3, stats.count);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 2.0f, sensing_stats_mean(&stats));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, sensing_stats_variance(&stats));
}

static void test_hampel_center(void)
{
    const float single[] = {7.0f};
    const float outlier[] = {10.0f, 10.0f, 11.0f, 80.0f, 9.0f, 10.0f, 10.0f};
    const float no_outlier[] = {8.0f, 9.0f, 11.0f, 10.0f, 12.0f};
    const float zero_mad_outlier[] = {10.0f, 10.0f, 80.0f, 10.0f, 10.0f};
    const float zero_mad_center[] = {10.0f, 10.0f, 10.0f, 10.0f, 10.0f};
    float max_window[SENSING_HAMPEL_MAX_WINDOW];
    float too_long[33] = {0};

    for (size_t index = 0; index < SENSING_HAMPEL_MAX_WINDOW; index++) {
        max_window[index] = 4.0f;
    }

    TEST_ASSERT_FLOAT_WITHIN(0.001f, 7.0f, sensing_hampel_center(single, 1, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f,
                             sensing_hampel_center(max_window, SENSING_HAMPEL_MAX_WINDOW, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, sensing_hampel_center(outlier, 7, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, sensing_hampel_center(outlier, 7, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 11.0f, sensing_hampel_center(no_outlier, 5, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, sensing_hampel_center(zero_mad_outlier, 5, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 10.0f, sensing_hampel_center(zero_mad_center, 5, 5.0f));

    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_hampel_center(NULL, 7, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_hampel_center(outlier, 6, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_hampel_center(too_long, 33, 5.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, sensing_hampel_center(outlier, 7, -1.0f));
}

int main(void)
{
    sensing_csi_frame_t frame = sensing_test_frame();

    TEST_ASSERT_EQUAL_INT(1, sensing_core_api_version());
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));

    frame.first_word_invalid = true;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));

    frame.first_word_invalid = false;
    frame.csi_len = 3;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));

    TEST_ASSERT_FLOAT_WITHIN(0.001f, 5.0f, sensing_iq_amplitude(3, 4));

    TEST_ASSERT_FALSE(sensing_frame_is_valid(NULL));

    frame = sensing_test_frame();
    frame.csi_len = 24;
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));
    frame.csi_len = 384;
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));
    frame.csi_len = 23;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));
    frame.csi_len = 25;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));
    frame.csi_len = 385;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));

    TEST_ASSERT_FLOAT_WITHIN(0.001f,
                             sqrtf(32768.0f),
                             sensing_iq_amplitude(INT8_MIN, INT8_MIN));

    frame = sensing_test_frame();
    frame.rssi = -95;
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));
    frame.rssi = -10;
    TEST_ASSERT_TRUE(sensing_frame_is_valid(&frame));
    frame.rssi = -96;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));
    frame.rssi = -9;
    TEST_ASSERT_FALSE(sensing_frame_is_valid(&frame));

    test_online_stats();
    test_hampel_center();

    return test_finish();
}

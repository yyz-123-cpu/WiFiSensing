#include "sensing_core.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

#define TEST_CALIBRATION_FRAMES 100
#define TEST_CALIBRATION_CSI_BYTES 128
#define TEST_CALIBRATION_SUBCARRIERS (TEST_CALIBRATION_CSI_BYTES / 2)

static sensing_csi_frame_t sensing_test_frame(void)
{
    sensing_csi_frame_t frame = {0};

    frame.rssi = -50;
    frame.csi_len = 24;
    return frame;
}

static bool sensing_test_is_stable_subcarrier(size_t index)
{
    return index >= 4 && index <= 48 && index % 4 == 0;
}

static sensing_csi_frame_t sensing_calibration_frame(uint32_t frame_index)
{
    sensing_csi_frame_t frame = sensing_test_frame();

    frame.csi_len = TEST_CALIBRATION_CSI_BYTES;
    for (size_t index = 0; index < TEST_CALIBRATION_SUBCARRIERS; index++) {
        const int8_t real = sensing_test_is_stable_subcarrier(index)
                                ? (int8_t)(49 + frame_index % 3)
                                : (frame_index % 2 == 0 ? 10 : 90);
        frame.csi[index * 2] = 0;
        frame.csi[index * 2 + 1] = real;
    }
    return frame;
}

static void assert_calibration_is_zero(const sensing_calibration_t *calibration)
{
    TEST_ASSERT_EQUAL_INT(0, calibration->count);
    for (size_t index = 0; index < SENSING_SELECTED_SUBCARRIERS; index++) {
        TEST_ASSERT_EQUAL_INT(0, calibration->indices[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, calibration->baseline_mean[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, calibration->baseline_stddev[index]);
    }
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

static void test_calibrator_selects_stable_subcarriers(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;
    sensing_csi_frame_t invalid = sensing_calibration_frame(0);

    sensing_calibrator_init(&calibrator);
    TEST_ASSERT_EQUAL_INT(0, calibrator.valid_frames);

    invalid.first_word_invalid = true;
    TEST_ASSERT_FALSE(sensing_calibrator_push(&calibrator, &invalid));
    TEST_ASSERT_EQUAL_INT(0, calibrator.valid_frames);

    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES; frame_index++) {
        sensing_csi_frame_t frame = sensing_calibration_frame(frame_index);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_EQUAL_INT(TEST_CALIBRATION_FRAMES, calibrator.valid_frames);
    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS, calibration.count);

    for (size_t index = 0; index < SENSING_SELECTED_SUBCARRIERS; index++) {
        const uint8_t expected_index = (uint8_t)((index + 1) * 4);

        TEST_ASSERT_EQUAL_INT(expected_index, calibration.indices[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.02f, 49.99f, calibration.baseline_mean[index]);
        TEST_ASSERT_TRUE(calibration.baseline_stddev[index] >= 0.001f);
        if (index > 0) {
            TEST_ASSERT_TRUE(calibration.indices[index] -
                                 calibration.indices[index - 1] >=
                             2);
        }
    }
}

static void test_calibrator_rejects_too_few_frames(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0;
         frame_index < SENSING_MIN_CALIBRATION_FRAMES - 1;
         frame_index++) {
        sensing_csi_frame_t frame = sensing_calibration_frame(frame_index);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    memset(&calibration, 0xa5, sizeof(calibration));
    TEST_ASSERT_FALSE(sensing_calibrator_finalize(&calibrator, &calibration));
    assert_calibration_is_zero(&calibration);
}

static void test_calibrator_rejects_too_few_candidates(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;
    sensing_csi_frame_t frame = sensing_test_frame();

    for (size_t index = 0; index < frame.csi_len / 2; index++) {
        frame.csi[index * 2 + 1] = 50;
    }

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES; frame_index++) {
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    memset(&calibration, 0xa5, sizeof(calibration));
    TEST_ASSERT_FALSE(sensing_calibrator_finalize(&calibrator, &calibration));
    assert_calibration_is_zero(&calibration);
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
    test_calibrator_selects_stable_subcarriers();
    test_calibrator_rejects_too_few_frames();
    test_calibrator_rejects_too_few_candidates();

    return test_finish();
}

#include "sensing_core.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

#define TEST_CALIBRATION_FRAMES 100
#define TEST_CALIBRATION_CSI_BYTES 128
#define TEST_CALIBRATION_SUBCARRIERS (TEST_CALIBRATION_CSI_BYTES / 2)
#define TEST_PIPELINE_FRAMES 120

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

static sensing_csi_frame_t sensing_carrier_health_frame(
    uint32_t frame_index,
    bool fewer_than_twelve_healthy)
{
    static const uint8_t candidates[] = {
        2, 6, 10, 14, 18, 22, 26, 30, 34, 38, 42, 46, 50, 54, 58,
    };
    sensing_csi_frame_t frame = sensing_test_frame();
    const size_t healthy_end = sizeof(candidates) / sizeof(candidates[0]) -
                               (fewer_than_twelve_healthy ? 1U : 0U);

    frame.csi_len = TEST_CALIBRATION_CSI_BYTES;
    for (size_t carrier = 0; carrier < TEST_CALIBRATION_SUBCARRIERS; carrier++) {
        frame.csi[carrier * 2] = 0;
        frame.csi[carrier * 2 + 1] = frame_index % 2 == 0 ? 10 : 90;
    }
    for (size_t candidate = 3; candidate < healthy_end; candidate++) {
        const size_t carrier = candidates[candidate];

        frame.csi[carrier * 2] = 0;
        frame.csi[carrier * 2 + 1] = (int8_t)(49 + frame_index % 3);
    }

    frame.csi[2 * 2] = frame_index < 95 ? 0 : INT8_MAX;
    frame.csi[2 * 2 + 1] = 0;

    frame.csi[6 * 2] = frame_index % 20 == 0 ? INT8_MAX : 0;
    frame.csi[6 * 2 + 1] = frame_index % 20 == 0
                               ? 0
                               : (frame_index % 2 == 0 ? 5 : 120);

    frame.csi[10 * 2] = 0;
    frame.csi[10 * 2 + 1] = frame_index % 2 == 0 ? 5 : 120;
    return frame;
}

static sensing_csi_frame_t sensing_spectral_selection_frame(uint32_t frame_index)
{
    static const uint8_t candidates[] = {
        4, 6, 8, 10, 12, 14, 16, 20, 24, 32, 40, 48, 52, 56, 60,
    };
    sensing_csi_frame_t frame = sensing_test_frame();

    frame.csi_len = TEST_CALIBRATION_CSI_BYTES;
    for (size_t carrier = 0; carrier < TEST_CALIBRATION_SUBCARRIERS; carrier++) {
        frame.csi[carrier * 2] = 0;
        frame.csi[carrier * 2 + 1] = frame_index % 2 == 0 ? 10 : 90;
    }
    for (size_t candidate = 0;
         candidate < sizeof(candidates) / sizeof(candidates[0]);
         candidate++) {
        const size_t carrier = candidates[candidate];
        const int8_t amplitude = candidate < 12
                                     ? (int8_t)(49 + frame_index % 3)
                                     : (int8_t)(46 + frame_index % 9);

        frame.csi[carrier * 2] = 0;
        frame.csi[carrier * 2 + 1] = amplitude;
    }
    return frame;
}

static sensing_csi_frame_t sensing_zero_mad_cohort_frame(uint32_t frame_index)
{
    sensing_csi_frame_t frame = sensing_test_frame();

    frame.csi_len = 50;
    for (size_t carrier = 0; carrier < frame.csi_len / 2; carrier++) {
        frame.csi[carrier * 2] = 0;
        frame.csi[carrier * 2 + 1] = carrier % 2 == 0 ? 50 : 0;
    }
    frame.csi[24 * 2 + 1] = frame_index % 2 == 0 ? 40 : 60;
    return frame;
}

static void assert_calibration_is_zero(const sensing_calibration_t *calibration)
{
    TEST_ASSERT_EQUAL_INT(0, calibration->count);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, calibration->baseline_rssi);
    TEST_ASSERT_EQUAL_INT(0, calibration->healthy_candidates);
    TEST_ASSERT_EQUAL_INT(0, calibration->rejected_dead);
    TEST_ASSERT_EQUAL_INT(0, calibration->rejected_saturated);
    TEST_ASSERT_EQUAL_INT(0, calibration->rejected_noisy);
    for (size_t index = 0; index < SENSING_SELECTED_SUBCARRIERS; index++) {
        TEST_ASSERT_EQUAL_INT(0, calibration->indices[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, calibration->baseline_center_log[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, calibration->baseline_scale_log[index]);
    }
}

static sensing_calibration_t sensing_pipeline_calibration(void)
{
    sensing_calibration_t calibration = {0};

    calibration.count = SENSING_SELECTED_SUBCARRIERS;
    for (size_t index = 0; index < SENSING_SELECTED_SUBCARRIERS; index++) {
        calibration.indices[index] = (uint8_t)((index + 1) * 4);
        calibration.baseline_center_log[index] = log1pf(50.0f);
        calibration.baseline_scale_log[index] = 0.04f;
    }
    calibration.baseline_rssi = -50.0f;
    return calibration;
}

static sensing_csi_frame_t sensing_pipeline_frame(uint32_t sequence, int8_t amplitude)
{
    sensing_csi_frame_t frame = sensing_test_frame();

    frame.sequence = sequence;
    frame.timestamp_us = sequence * 10000;
    frame.csi_len = TEST_CALIBRATION_CSI_BYTES;
    for (size_t index = 0; index < TEST_CALIBRATION_SUBCARRIERS; index++) {
        frame.csi[index * 2] = 0;
        frame.csi[index * 2 + 1] = amplitude;
    }
    return frame;
}

static void sensing_pipeline_set_first_phase(sensing_csi_frame_t *frame,
                                             int8_t imaginary,
                                             int8_t real)
{
    const size_t offset = 4 * 2;

    frame->csi[offset] = imaginary;
    frame->csi[offset + 1] = real;
}

static void sensing_pipeline_set_selected_phase(sensing_csi_frame_t *frame,
                                                const sensing_calibration_t *calibration,
                                                int8_t imaginary,
                                                int8_t real)
{
    for (size_t index = 0; index < calibration->count; index++) {
        const size_t offset = calibration->indices[index] * 2;

        frame->csi[offset] = imaginary;
        frame->csi[offset + 1] = real;
    }
}

static void sensing_pipeline_set_selected_amplitude_range(
    sensing_csi_frame_t *frame,
    const sensing_calibration_t *calibration,
    size_t first,
    size_t count,
    int8_t amplitude)
{
    for (size_t index = first; index < first + count; index++) {
        const size_t offset = calibration->indices[index] * 2;

        frame->csi[offset] = 0;
        frame->csi[offset + 1] = amplitude;
    }
}

static void assert_feature_scores_are_bounded(const sensing_feature_t *feature)
{
    TEST_ASSERT_TRUE(isfinite(feature->quality_score));
    TEST_ASSERT_TRUE(isfinite(feature->motion_score));
    TEST_ASSERT_TRUE(isfinite(feature->presence_score));
    TEST_ASSERT_TRUE(isfinite(feature->impact_score));
    TEST_ASSERT_TRUE(feature->quality_score >= 0.0f && feature->quality_score <= 1.0f);
    TEST_ASSERT_TRUE(feature->motion_score >= 0.0f && feature->motion_score <= 1.0f);
    TEST_ASSERT_TRUE(feature->presence_score >= 0.0f && feature->presence_score <= 1.0f);
    TEST_ASSERT_TRUE(feature->impact_score >= 0.0f && feature->impact_score <= 1.0f);
}

static void assert_memory_is_zero(const void *memory, size_t length)
{
    const uint8_t *bytes = memory;

    for (size_t index = 0; index < length; index++) {
        TEST_ASSERT_EQUAL_INT(0, bytes[index]);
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
    sensing_calibration_t repeated;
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
    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &repeated));
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS, calibration.count);
    TEST_ASSERT_EQUAL_INT(calibration.count, repeated.count);
    TEST_ASSERT_TRUE(calibration.indices[0] <= 8);
    TEST_ASSERT_TRUE(calibration.indices[calibration.count - 1] >= 44);
    TEST_ASSERT_EQUAL_INT(0,
                          memcmp(calibration.indices,
                                 repeated.indices,
                                 sizeof(calibration.indices)));

    for (size_t index = 0; index < SENSING_SELECTED_SUBCARRIERS; index++) {
        TEST_ASSERT_TRUE(sensing_test_is_stable_subcarrier(calibration.indices[index]));
        TEST_ASSERT_FLOAT_WITHIN(0.06f, log1pf(50.0f),
                                 calibration.baseline_center_log[index]);
        TEST_ASSERT_TRUE(isfinite(calibration.baseline_scale_log[index]));
        TEST_ASSERT_TRUE(calibration.baseline_scale_log[index] >= 0.015f);
        TEST_ASSERT_TRUE(calibration.baseline_scale_log[index] < 0.20f);
        TEST_ASSERT_FLOAT_WITHIN(0.000001f,
                                 calibration.baseline_center_log[index],
                                 repeated.baseline_center_log[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.000001f,
                                 calibration.baseline_scale_log[index],
                                 repeated.baseline_scale_log[index]);
        if (index > 0) {
            TEST_ASSERT_TRUE(calibration.indices[index] >
                             calibration.indices[index - 1]);
            TEST_ASSERT_TRUE(calibration.indices[index] -
                                 calibration.indices[index - 1] >= 2);
        }
    }
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS,
                          calibration.healthy_candidates);
    TEST_ASSERT_EQUAL_INT(0, calibration.rejected_dead);
    TEST_ASSERT_EQUAL_INT(0, calibration.rejected_saturated);
    TEST_ASSERT_EQUAL_INT(TEST_CALIBRATION_SUBCARRIERS -
                              SENSING_SELECTED_SUBCARRIERS,
                          calibration.rejected_noisy);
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

static void test_calibrator_rejects_dead_saturated_and_noisy_carriers(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES;
         frame_index++) {
        sensing_csi_frame_t frame =
            sensing_carrier_health_frame(frame_index, false);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 2));
    TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 6));
    TEST_ASSERT_FALSE(calibration_contains_index(&calibration, 10));
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS,
                          calibration.healthy_candidates);
    TEST_ASSERT_EQUAL_INT(1, calibration.rejected_dead);
    TEST_ASSERT_EQUAL_INT(1, calibration.rejected_saturated);
    TEST_ASSERT_EQUAL_INT(50, calibration.rejected_noisy);
}

static void test_calibrator_uses_absolute_noisy_limit_when_cohort_mad_is_zero(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES;
         frame_index++) {
        sensing_csi_frame_t frame = sensing_zero_mad_cohort_frame(frame_index);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_EQUAL_INT(13, calibration.healthy_candidates);
    TEST_ASSERT_EQUAL_INT(12, calibration.rejected_dead);
    TEST_ASSERT_EQUAL_INT(0, calibration.rejected_saturated);
    TEST_ASSERT_EQUAL_INT(0, calibration.rejected_noisy);
}

static void test_calibrator_distributes_selection_deterministically(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;
    sensing_calibration_t repeated;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES;
         frame_index++) {
        sensing_csi_frame_t frame = sensing_spectral_selection_frame(frame_index);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &repeated));
    TEST_ASSERT_EQUAL_INT(SENSING_SELECTED_SUBCARRIERS, calibration.count);
    TEST_ASSERT_EQUAL_INT(calibration.count, repeated.count);
    TEST_ASSERT_EQUAL_INT(15, calibration.healthy_candidates);
    TEST_ASSERT_TRUE(calibration.indices[0] <= 8);
    TEST_ASSERT_TRUE(calibration.indices[calibration.count - 1] >= 56);
    TEST_ASSERT_EQUAL_INT(0,
                          memcmp(calibration.indices,
                                 repeated.indices,
                                 sizeof(calibration.indices)));
    for (size_t index = 0; index < calibration.count; index++) {
        if (index > 0) {
            TEST_ASSERT_TRUE(calibration.indices[index] >
                             calibration.indices[index - 1]);
            TEST_ASSERT_TRUE(calibration.indices[index] -
                                 calibration.indices[index - 1] >=
                             2);
        }
        TEST_ASSERT_FLOAT_WITHIN(0.000001f,
                                 calibration.baseline_center_log[index],
                                 repeated.baseline_center_log[index]);
        TEST_ASSERT_FLOAT_WITHIN(0.000001f,
                                 calibration.baseline_scale_log[index],
                                 repeated.baseline_scale_log[index]);
    }
}

static void test_calibrator_rejects_fewer_than_twelve_healthy_carriers(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t frame_index = 0; frame_index < TEST_CALIBRATION_FRAMES;
         frame_index++) {
        sensing_csi_frame_t frame =
            sensing_carrier_health_frame(frame_index, true);
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    memset(&calibration, 0xa5, sizeof(calibration));
    TEST_ASSERT_FALSE(sensing_calibrator_finalize(&calibrator, &calibration));
    assert_calibration_is_zero(&calibration);
}

static void test_calibrator_rejects_mismatched_csi_length(void)
{
    sensing_calibrator_t calibrator;
    sensing_csi_frame_t first = sensing_calibration_frame(0);
    sensing_csi_frame_t mismatched = sensing_calibration_frame(1);

    sensing_calibrator_init(&calibrator);
    TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &first));
    TEST_ASSERT_EQUAL_INT(TEST_CALIBRATION_SUBCARRIERS,
                          calibrator.observed_subcarriers);

    mismatched.csi_len -= 2;
    TEST_ASSERT_FALSE(sensing_calibrator_push(&calibrator, &mismatched));
    TEST_ASSERT_EQUAL_INT(1, calibrator.valid_frames);
}

static void test_calibrator_rejects_frame_at_uint16_capacity_without_mutation(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibrator_t before_push;
    sensing_csi_frame_t frame = sensing_calibration_frame(0);

    sensing_calibrator_init(&calibrator);
    calibrator.valid_frames = UINT16_MAX;
    calibrator.observed_subcarriers = TEST_CALIBRATION_SUBCARRIERS;
    before_push = calibrator;

    TEST_ASSERT_FALSE(sensing_calibrator_push(&calibrator, &frame));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before_push, &calibrator, sizeof(calibrator)));
}

static void test_calibrator_histogram_counters_saturate(void)
{
    sensing_calibrator_t calibrator;
    sensing_csi_frame_t frame = sensing_calibration_frame(0);
    const size_t carrier = 4;

    sensing_calibrator_init(&calibrator);
    TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));

    calibrator.sample_count[carrier] = UINT16_MAX;
    calibrator.zero_iq_count[carrier] = UINT16_MAX;
    calibrator.saturation_count[carrier] = UINT16_MAX;
    for (size_t bin = 0; bin < SENSING_CALIBRATION_HISTOGRAM_BINS; bin++) {
        calibrator.amplitude_histogram[carrier][bin] = UINT16_MAX;
    }

    frame.csi[carrier * 2] = INT8_MAX;
    frame.csi[carrier * 2 + 1] = INT8_MAX;
    TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));

    TEST_ASSERT_EQUAL_INT(UINT16_MAX, calibrator.sample_count[carrier]);
    TEST_ASSERT_EQUAL_INT(UINT16_MAX, calibrator.zero_iq_count[carrier]);
    TEST_ASSERT_EQUAL_INT(UINT16_MAX, calibrator.saturation_count[carrier]);
    for (size_t bin = 0; bin < SENSING_CALIBRATION_HISTOGRAM_BINS; bin++) {
        TEST_ASSERT_EQUAL_INT(UINT16_MAX,
                              calibrator.amplitude_histogram[carrier][bin]);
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

static void test_pipeline_rejects_invalid_calibration_and_stays_small(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();

    TEST_ASSERT_TRUE(sizeof(pipeline) < 2048);

    memset(&pipeline, 0xa5, sizeof(pipeline));
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, NULL));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));

    memset(&pipeline, 0xa5, sizeof(pipeline));
    calibration.count = 0;
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, &calibration));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));

    calibration = sensing_pipeline_calibration();
    calibration.indices[1] = calibration.indices[0] + 1;
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, &calibration));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));

    calibration = sensing_pipeline_calibration();
    calibration.baseline_scale_log[3] = 0.0f;
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, &calibration));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));

    calibration = sensing_pipeline_calibration();
    calibration.baseline_center_log[3] = NAN;
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, &calibration));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));
}

static void test_pipeline_rejects_out_of_range_calibration_index(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    calibration.indices[SENSING_SELECTED_SUBCARRIERS - 1] = SENSING_MAX_SUBCARRIERS;
    memset(&pipeline, 0xa5, sizeof(pipeline));
    TEST_ASSERT_FALSE(sensing_pipeline_init(&pipeline, &calibration));
    assert_memory_is_zero(&pipeline, sizeof(pipeline));
    TEST_ASSERT_FALSE(sensing_pipeline_get_feature(&pipeline, &feature));
}

static void test_pipeline_quiet_frames_have_low_activity_and_high_quality(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= TEST_PIPELINE_FRAMES; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.motion_score < 0.2f);
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
    TEST_ASSERT_TRUE(feature.quality_score > 0.99f);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, feature.loss_rate);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, feature.packet_rate);
    TEST_ASSERT_EQUAL_INT(0, feature.health_flags);
    TEST_ASSERT_EQUAL_INT(TEST_PIPELINE_FRAMES, feature.sequence);
    TEST_ASSERT_EQUAL_INT(TEST_PIPELINE_FRAMES * 10, feature.timestamp_ms);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_copies_calibration_and_tracks_rssi_delta(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    sensing_csi_frame_t first = sensing_pipeline_frame(1, 50);
    sensing_csi_frame_t second = sensing_pipeline_frame(2, 50);

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    memset(&calibration, 0, sizeof(calibration));

    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &first));
    second.rssi = -40;
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &second));
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, feature.baseline_distance);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.0f, feature.rssi_delta);
}

static void test_calibrator_records_empty_scene_rssi_baseline(void)
{
    sensing_calibrator_t calibrator;
    sensing_calibration_t calibration;

    sensing_calibrator_init(&calibrator);
    for (uint32_t index = 0; index < TEST_CALIBRATION_FRAMES; index++) {
        sensing_csi_frame_t frame = sensing_calibration_frame(index);

        frame.rssi = index % 2 == 0 ? -52 : -48;
        TEST_ASSERT_TRUE(sensing_calibrator_push(&calibrator, &frame));
    }

    TEST_ASSERT_TRUE(sensing_calibrator_finalize(&calibrator, &calibration));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, -50.0f, calibration.baseline_rssi);
}

static void test_pipeline_rssi_spike_does_not_trigger_static_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 80; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = sequence == 40 ? -54 : -50;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.presence_score < 0.2f);
}

static void test_pipeline_slow_empty_scene_rssi_drift_does_not_trigger_static_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    calibration.baseline_rssi = -50.6f;
    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 2000; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = sequence <= 1000 ? -50 : -49;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.presence_score < 0.2f);
    TEST_ASSERT_TRUE(fabsf(feature.rssi_delta) < 1.0f);
}

static void test_pipeline_sustained_rssi_shift_enters_static_presence_within_300_ms(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 31; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -53;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.45f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.60f);
}

static void test_pipeline_sustained_rssi_shift_does_not_enter_before_300_ms(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 30; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -53;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score < 0.35f);
}

static void test_pipeline_rssi_shift_with_350_ms_frame_gap_does_not_enter_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    sensing_csi_frame_t first = sensing_pipeline_frame(1, 50);
    sensing_csi_frame_t after_gap = sensing_pipeline_frame(36, 50);

    first.rssi = -53;
    after_gap.rssi = -53;
    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &first));
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &after_gap));
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score < 0.25f);
}

static void test_pipeline_sustained_rssi_shift_enters_and_exits_static_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    uint32_t sequence = 1;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (; sequence <= 100; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -53;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.50f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.60f);

    for (; sequence <= 200; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -50;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score < 0.25f);
}

static void test_pipeline_rssi_only_static_presence_stays_below_local_change_threshold(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 120; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -54;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.50f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.60f);
}

static void test_pipeline_quiet_rssi_only_static_shift_rebases_and_releases(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 120; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -54;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.50f);

    for (uint32_t sequence = 121; sequence <= 520; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -54;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(fabsf(feature.rssi_delta) < 1.0f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.30f);
}

static void test_pipeline_quiet_rssi_shift_with_stable_link_noise_rebases(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 120; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -56;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.50f);

    for (uint32_t sequence = 121; sequence <= 720; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -56;
        sensing_pipeline_set_selected_amplitude_range(
            &frame,
            &calibration,
            SENSING_SELECTED_SUBCARRIERS / 2,
            SENSING_SELECTED_SUBCARRIERS / 2,
            54);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(fabsf(feature.rssi_delta) < 1.0f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.30f);
}

static void test_pipeline_static_presence_uses_hysteresis_and_absolute_rssi_shift(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    uint32_t sequence = 1;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (; sequence <= 100; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -47;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.50f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.60f);

    for (; sequence <= 220; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -49;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score > 0.35f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.60f);

    for (; sequence <= 320; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -50;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score < 0.25f);
}

static void test_pipeline_long_frame_gap_resets_static_presence_debounce(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 20; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        frame.rssi = -53;
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    sensing_csi_frame_t after_gap = sensing_pipeline_frame(200, 50);
    after_gap.rssi = -53;
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &after_gap));
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FALSE(pipeline.static_occupied);
    TEST_ASSERT_TRUE(feature.presence_score < 0.25f);
}

static void test_pipeline_tracks_spatial_variation_of_selected_subcarriers(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_csi_frame_t uniform = sensing_pipeline_frame(1, 54);
    sensing_csi_frame_t uneven = sensing_pipeline_frame(2, 50);

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &uniform));
    TEST_ASSERT_TRUE(isfinite(pipeline.latest_spatial_cv));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, pipeline.latest_spatial_cv);

    for (size_t index = SENSING_SELECTED_SUBCARRIERS / 2;
         index < SENSING_SELECTED_SUBCARRIERS;
         index++) {
        const size_t csi_index = calibration.indices[index] * 2;

        uneven.csi[csi_index + 1] = 62;
    }
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &uneven));
    TEST_ASSERT_TRUE(isfinite(pipeline.latest_spatial_cv));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, pipeline.latest_spatial_cv);
}

static void test_pipeline_common_amplitude_changes_do_not_trigger_activity(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= TEST_PIPELINE_FRAMES; sequence++) {
        const int8_t amplitude = sequence % 2 == 0 ? 50 : 70;
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, amplitude);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.motion_score < 0.2f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.2f);
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_quiet_static_spatial_bias_rebases_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    uint32_t sequence = 1;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (; sequence <= 120; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    for (; sequence <= 620; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);
        sensing_pipeline_set_selected_amplitude_range(
            &frame,
            &calibration,
            SENSING_SELECTED_SUBCARRIERS / 2,
            SENSING_SELECTED_SUBCARRIERS / 2,
            54);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.motion_score < 0.2f);
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
    TEST_ASSERT_TRUE(feature.presence_score < 0.25f);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_local_amplitude_changes_raise_motion_and_presence(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= TEST_PIPELINE_FRAMES; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        if (sequence % 2 != 0) {
            sensing_pipeline_set_selected_amplitude_range(
                &frame,
                &calibration,
                SENSING_SELECTED_SUBCARRIERS / 2,
                SENSING_SELECTED_SUBCARRIERS / 2,
                100);
        }
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.motion_score > 0.6f);
    TEST_ASSERT_TRUE(feature.presence_score > 0.6f);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_single_frame_spatial_spike_is_filtered(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= SENSING_FAST_WINDOW; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    sensing_csi_frame_t spike = sensing_pipeline_frame(SENSING_FAST_WINDOW + 1, 50);
    sensing_pipeline_set_selected_amplitude_range(
        &spike,
        &calibration,
        SENSING_SELECTED_SUBCARRIERS / 2,
        SENSING_SELECTED_SUBCARRIERS / 2,
        100);
    TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &spike));

    for (uint32_t offset = 1; offset <= 2; offset++) {
        sensing_csi_frame_t quiet =
            sensing_pipeline_frame(SENSING_FAST_WINDOW + 1 + offset, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &quiet));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
    TEST_ASSERT_TRUE(feature.motion_score < 0.2f);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_sustained_impact_is_retained_within_fast_window(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;
    float retained_impact;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= SENSING_FAST_WINDOW; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    for (uint32_t offset = 0; offset <= 1; offset++) {
        sensing_csi_frame_t impact =
            sensing_pipeline_frame(SENSING_FAST_WINDOW + 1 + offset, 50);
        sensing_pipeline_set_selected_amplitude_range(
            &impact,
            &calibration,
            SENSING_SELECTED_SUBCARRIERS / 2,
            SENSING_SELECTED_SUBCARRIERS / 2,
            100);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &impact));
    }

    for (uint32_t offset = 2; offset <= 3; offset++) {
        sensing_csi_frame_t quiet =
            sensing_pipeline_frame(SENSING_FAST_WINDOW + 1 + offset, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &quiet));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.impact_score > 0.8f);
    retained_impact = feature.impact_score;

    for (uint32_t offset = 4;
         offset <= SENSING_FAST_WINDOW + SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW + 2;
         offset++) {
        sensing_csi_frame_t quiet =
            sensing_pipeline_frame(SENSING_FAST_WINDOW + 1 + offset, 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &quiet));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.impact_score < retained_impact);
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
    assert_feature_scores_are_bounded(&feature);
}

static void test_pipeline_invalid_push_only_lowers_quality(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t before;
    sensing_feature_t after;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= 20; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, sequence % 2 == 0 ? 50 : 70);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &before));

    sensing_csi_frame_t invalid = sensing_pipeline_frame(21, 100);
    invalid.first_word_invalid = true;
    TEST_ASSERT_FALSE(sensing_pipeline_push(&pipeline, &invalid));
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &after));

    TEST_ASSERT_TRUE(after.quality_score < before.quality_score);
    TEST_ASSERT_TRUE(after.loss_rate > before.loss_rate);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, before.motion_score, after.motion_score);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, before.impact_score, after.impact_score);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, before.baseline_distance, after.baseline_distance);
    TEST_ASSERT_FLOAT_WITHIN(0.0f,
                             before.phase_acceleration_peak,
                             after.phase_acceleration_peak);
    TEST_ASSERT_EQUAL_INT(before.sequence, after.sequence);
    TEST_ASSERT_EQUAL_INT(before.timestamp_ms, after.timestamp_ms);
    assert_feature_scores_are_bounded(&after);
}

static void test_pipeline_phase_unwrap_avoids_boundary_spike(void)
{
    sensing_pipeline_t crossing_pipeline;
    sensing_pipeline_t jump_pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t crossing;
    sensing_feature_t jump;
    const int8_t crossing_imaginary[] = {7, 3, -3, -7};

    TEST_ASSERT_TRUE(sensing_pipeline_init(&crossing_pipeline, &calibration));
    for (uint32_t index = 0; index < 4; index++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(index + 1, 50);
        sensing_pipeline_set_first_phase(&frame, crossing_imaginary[index], -50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&crossing_pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&crossing_pipeline, &crossing));
    TEST_ASSERT_TRUE(crossing.phase_acceleration_peak < 0.3f);

    TEST_ASSERT_TRUE(sensing_pipeline_init(&jump_pipeline, &calibration));
    for (uint32_t index = 0; index < 3; index++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(index + 1, 50);
        sensing_pipeline_set_first_phase(&frame, index < 2 ? 0 : 50, index < 2 ? 50 : 0);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&jump_pipeline, &frame));
    }
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&jump_pipeline, &jump));
    TEST_ASSERT_TRUE(jump.phase_acceleration_peak > crossing.phase_acceleration_peak + 0.8f);
}

static void test_pipeline_common_phase_rotation_does_not_trigger_impact(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= SENSING_FAST_WINDOW; sequence++) {
        sensing_csi_frame_t frame = sensing_pipeline_frame(sequence, 50);

        sensing_pipeline_set_selected_phase(&frame,
                                            &calibration,
                                            sequence % 2 == 0 ? 50 : 0,
                                            sequence % 2 == 0 ? 0 : 50);
        TEST_ASSERT_TRUE(sensing_pipeline_push(&pipeline, &frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_TRUE(feature.phase_acceleration_peak > 1.5f);
    TEST_ASSERT_TRUE(feature.impact_score < 0.2f);
}

static void test_pipeline_diagnostic_separates_common_and_spatial_changes(void)
{
    sensing_pipeline_t common_pipeline;
    sensing_pipeline_t spatial_pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_diagnostic_t common;
    sensing_diagnostic_t spatial;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&common_pipeline, &calibration));
    TEST_ASSERT_TRUE(sensing_pipeline_init(&spatial_pipeline, &calibration));
    for (uint32_t sequence = 1; sequence <= SENSING_FAST_WINDOW; sequence++) {
        const int8_t common_amplitude = sequence == 2 ? 60 : (sequence == 3 ? 40 : 50);
        sensing_csi_frame_t common_frame = sensing_pipeline_frame(sequence, common_amplitude);
        sensing_csi_frame_t spatial_frame = sensing_pipeline_frame(sequence, 50);

        if (sequence == 2) {
            sensing_pipeline_set_selected_amplitude_range(
                &spatial_frame,
                &calibration,
                SENSING_SELECTED_SUBCARRIERS / 2,
                SENSING_SELECTED_SUBCARRIERS / 2,
                60);
        }
        TEST_ASSERT_TRUE(sensing_pipeline_push(&common_pipeline, &common_frame));
        TEST_ASSERT_TRUE(sensing_pipeline_push(&spatial_pipeline, &spatial_frame));
    }

    TEST_ASSERT_TRUE(sensing_pipeline_get_diagnostic(&common_pipeline, &common));
    TEST_ASSERT_TRUE(sensing_pipeline_get_diagnostic(&spatial_pipeline, &spatial));
    TEST_ASSERT_TRUE(common.common_mode_peak > 9.0f);
    TEST_ASSERT_TRUE(common.spatial_residual_peak < 0.2f);
    TEST_ASSERT_TRUE(spatial.spatial_residual_peak > 2.0f);
    TEST_ASSERT_TRUE(spatial.common_mode_peak < common.common_mode_peak);
    TEST_ASSERT_TRUE(common.distance_peak > 4.0f);
    TEST_ASSERT_TRUE(spatial.distance_peak > 2.0f);
}

static void test_pipeline_rejects_frame_missing_selected_subcarriers(void)
{
    sensing_pipeline_t pipeline;
    sensing_calibration_t calibration = sensing_pipeline_calibration();
    sensing_csi_frame_t short_frame = sensing_test_frame();
    sensing_feature_t feature;

    TEST_ASSERT_TRUE(sensing_pipeline_init(&pipeline, &calibration));
    TEST_ASSERT_FALSE(sensing_pipeline_push(&pipeline, &short_frame));
    TEST_ASSERT_TRUE(sensing_pipeline_get_feature(&pipeline, &feature));
    TEST_ASSERT_FLOAT_WITHIN(0.0f, 0.0f, feature.quality_score);
    TEST_ASSERT_FLOAT_WITHIN(0.0f, 1.0f, feature.loss_rate);
}

int main(void)
{
    sensing_csi_frame_t frame = sensing_test_frame();

    TEST_ASSERT_EQUAL_INT(3, sensing_core_api_version());
    TEST_ASSERT_TRUE(sizeof(sensing_calibrator_t) < 32U * 1024U);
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
    test_calibrator_uses_robust_log_scale_with_quantization_floor();
    test_calibrator_rejects_dead_saturated_and_noisy_carriers();
    test_calibrator_uses_absolute_noisy_limit_when_cohort_mad_is_zero();
    test_calibrator_distributes_selection_deterministically();
    test_calibrator_rejects_fewer_than_twelve_healthy_carriers();
    test_calibrator_rejects_mismatched_csi_length();
    test_calibrator_rejects_frame_at_uint16_capacity_without_mutation();
    test_calibrator_histogram_counters_saturate();
    test_calibrator_rejects_too_few_frames();
    test_calibrator_rejects_too_few_candidates();
    test_pipeline_rejects_invalid_calibration_and_stays_small();
    test_pipeline_rejects_out_of_range_calibration_index();
    test_pipeline_quiet_frames_have_low_activity_and_high_quality();
    test_pipeline_copies_calibration_and_tracks_rssi_delta();
    test_calibrator_records_empty_scene_rssi_baseline();
    test_pipeline_rssi_spike_does_not_trigger_static_presence();
    test_pipeline_slow_empty_scene_rssi_drift_does_not_trigger_static_presence();
    test_pipeline_rssi_shift_with_350_ms_frame_gap_does_not_enter_presence();
    test_pipeline_sustained_rssi_shift_does_not_enter_before_300_ms();
    test_pipeline_sustained_rssi_shift_enters_static_presence_within_300_ms();
    test_pipeline_sustained_rssi_shift_enters_and_exits_static_presence();
    test_pipeline_rssi_only_static_presence_stays_below_local_change_threshold();
    test_pipeline_quiet_rssi_only_static_shift_rebases_and_releases();
    test_pipeline_quiet_rssi_shift_with_stable_link_noise_rebases();
    test_pipeline_static_presence_uses_hysteresis_and_absolute_rssi_shift();
    test_pipeline_long_frame_gap_resets_static_presence_debounce();
    test_pipeline_tracks_spatial_variation_of_selected_subcarriers();
    test_pipeline_common_amplitude_changes_do_not_trigger_activity();
    test_pipeline_quiet_static_spatial_bias_rebases_presence();
    test_pipeline_local_amplitude_changes_raise_motion_and_presence();
    test_pipeline_single_frame_spatial_spike_is_filtered();
    test_pipeline_sustained_impact_is_retained_within_fast_window();
    test_pipeline_invalid_push_only_lowers_quality();
    test_pipeline_phase_unwrap_avoids_boundary_spike();
    test_pipeline_common_phase_rotation_does_not_trigger_impact();
    test_pipeline_diagnostic_separates_common_and_spatial_changes();
    test_pipeline_rejects_frame_missing_selected_subcarriers();

    return test_finish();
}

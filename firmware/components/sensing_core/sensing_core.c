#include "sensing_core.h"

#include <math.h>
#include <string.h>

#define SENSING_CALIBRATION_MEAN_EPSILON 0.000001f
#define SENSING_CALIBRATION_STDDEV_FLOOR 0.001f

static void sensing_sort_floats(float *values, size_t length)
{
    for (size_t index = 1; index < length; index++) {
        const float value = values[index];
        size_t position = index;

        while (position > 0 && values[position - 1] > value) {
            values[position] = values[position - 1];
            position--;
        }
        values[position] = value;
    }
}

int sensing_core_api_version(void)
{
    return 1;
}

bool sensing_frame_is_valid(const sensing_csi_frame_t *frame)
{
    return frame != NULL &&
           frame->csi_len >= 24 &&
           frame->csi_len <= SENSING_MAX_CSI_BYTES &&
           frame->csi_len % 2 == 0 &&
           !frame->first_word_invalid &&
           frame->rssi >= -95 &&
           frame->rssi <= -10;
}

float sensing_iq_amplitude(int8_t imaginary, int8_t real)
{
    const float imaginary_value = imaginary;
    const float real_value = real;

    return sqrtf(imaginary_value * imaginary_value + real_value * real_value);
}

void sensing_stats_push(sensing_online_stats_t *stats, float value)
{
    if (stats == NULL) {
        return;
    }

    stats->count++;
    const float delta = value - stats->mean;
    stats->mean += delta / (float)stats->count;
    const float delta_after_mean = value - stats->mean;
    stats->m2 += delta * delta_after_mean;
}

float sensing_stats_mean(const sensing_online_stats_t *stats)
{
    return stats == NULL || stats->count == 0 ? 0.0f : stats->mean;
}

float sensing_stats_variance(const sensing_online_stats_t *stats)
{
    return stats == NULL || stats->count < 2
               ? 0.0f
               : stats->m2 / (float)(stats->count - 1);
}

float sensing_hampel_center(const float *values, size_t length, float threshold)
{
    float sorted[SENSING_HAMPEL_MAX_WINDOW];
    float deviations[SENSING_HAMPEL_MAX_WINDOW];

    if (values == NULL ||
        length == 0 ||
        length > SENSING_HAMPEL_MAX_WINDOW ||
        length % 2 == 0 ||
        !(threshold >= 0.0f)) {
        return 0.0f;
    }

    for (size_t index = 0; index < length; index++) {
        sorted[index] = values[index];
    }
    sensing_sort_floats(sorted, length);

    const float median = sorted[length / 2];
    const float center = values[length / 2];

    for (size_t index = 0; index < length; index++) {
        deviations[index] = fabsf(values[index] - median);
    }
    sensing_sort_floats(deviations, length);

    const float mad = deviations[length / 2];
    if (mad == 0.0f) {
        return center == median ? center : median;
    }

    const float limit = threshold * 1.4826f * mad;
    return fabsf(center - median) > limit ? median : center;
}

void sensing_calibrator_init(sensing_calibrator_t *calibrator)
{
    if (calibrator != NULL) {
        memset(calibrator, 0, sizeof(*calibrator));
    }
}

bool sensing_calibrator_push(sensing_calibrator_t *calibrator, const sensing_csi_frame_t *frame)
{
    if (calibrator == NULL ||
        !sensing_frame_is_valid(frame) ||
        calibrator->valid_frames == UINT32_MAX) {
        return false;
    }

    const size_t subcarrier_count = frame->csi_len / 2;
    for (size_t index = 0; index < subcarrier_count; index++) {
        sensing_stats_push(&calibrator->amplitude[index],
                           sensing_iq_amplitude(frame->csi[index * 2],
                                                frame->csi[index * 2 + 1]));
    }
    calibrator->valid_frames++;
    return true;
}

static bool sensing_calibration_index_is_spaced(const sensing_calibration_t *calibration,
                                                uint8_t candidate)
{
    for (size_t index = 0; index < calibration->count; index++) {
        const uint8_t selected = calibration->indices[index];
        const uint8_t distance = selected > candidate ? selected - candidate : candidate - selected;

        if (distance < 2) {
            return false;
        }
    }
    return true;
}

static void sensing_sort_calibration_indices(sensing_calibration_t *calibration)
{
    for (size_t index = 1; index < calibration->count; index++) {
        const uint8_t value = calibration->indices[index];
        size_t position = index;

        while (position > 0 && calibration->indices[position - 1] > value) {
            calibration->indices[position] = calibration->indices[position - 1];
            position--;
        }
        calibration->indices[position] = value;
    }
}

bool sensing_calibrator_finalize(const sensing_calibrator_t *calibrator,
                                 sensing_calibration_t *calibration)
{
    bool ranked[SENSING_MAX_SUBCARRIERS] = {false};

    if (calibration == NULL) {
        return false;
    }
    memset(calibration, 0, sizeof(*calibration));
    if (calibrator == NULL || calibrator->valid_frames < SENSING_MIN_CALIBRATION_FRAMES) {
        return false;
    }

    for (size_t rank = 0; rank < SENSING_MAX_SUBCARRIERS; rank++) {
        size_t best_index = SENSING_MAX_SUBCARRIERS;
        float best_cv = 0.0f;

        for (size_t index = 0; index < SENSING_MAX_SUBCARRIERS; index++) {
            const sensing_online_stats_t *stats = &calibrator->amplitude[index];
            const float mean = sensing_stats_mean(stats);

            if (ranked[index] ||
                stats->count != calibrator->valid_frames ||
                !(fabsf(mean) > SENSING_CALIBRATION_MEAN_EPSILON)) {
                continue;
            }
            const float variance = sensing_stats_variance(stats);
            const float stddev = variance > 0.0f ? sqrtf(variance) : 0.0f;
            const float cv = stddev / fabsf(mean);

            if (best_index == SENSING_MAX_SUBCARRIERS ||
                cv < best_cv ||
                (cv == best_cv && index < best_index)) {
                best_index = index;
                best_cv = cv;
            }
        }

        if (best_index == SENSING_MAX_SUBCARRIERS) {
            break;
        }
        ranked[best_index] = true;
        if (sensing_calibration_index_is_spaced(calibration, (uint8_t)best_index)) {
            calibration->indices[calibration->count++] = (uint8_t)best_index;
            if (calibration->count == SENSING_SELECTED_SUBCARRIERS) {
                break;
            }
        }
    }

    if (calibration->count != SENSING_SELECTED_SUBCARRIERS) {
        memset(calibration, 0, sizeof(*calibration));
        return false;
    }

    sensing_sort_calibration_indices(calibration);
    for (size_t index = 0; index < calibration->count; index++) {
        const sensing_online_stats_t *stats = &calibrator->amplitude[calibration->indices[index]];
        const float variance = sensing_stats_variance(stats);
        const float stddev = variance > 0.0f ? sqrtf(variance) : 0.0f;

        calibration->baseline_mean[index] = sensing_stats_mean(stats);
        calibration->baseline_stddev[index] =
            stddev < SENSING_CALIBRATION_STDDEV_FLOOR ? SENSING_CALIBRATION_STDDEV_FLOOR : stddev;
    }
    return true;
}

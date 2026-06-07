#include "sensing_core.h"

#include <math.h>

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

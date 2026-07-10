#include "sensing_core.h"

#include <math.h>
#include <string.h>

#define SENSING_CALIBRATION_MEAN_EPSILON 0.000001f
#define SENSING_CALIBRATION_STDDEV_FLOOR 0.001f
#define SENSING_Z_SCORE_CLIP 6.0f
#define SENSING_HAMPEL_THRESHOLD 3.0f
#define SENSING_MOTION_DELTA_SCALE 2.0f
#define SENSING_MOTION_STDDEV_SCALE 1.5f
#define SENSING_PRESENCE_RESIDUAL_SCALE 1.5f
#define SENSING_IMPACT_SPATIAL_SCALE 1.5f
#define SENSING_PRESENCE_RESIDUAL_WEIGHT 0.6f
#define SENSING_PRESENCE_MOTION_WEIGHT 0.4f
#define SENSING_PRESENCE_ATTACK_ALPHA 0.35f
#define SENSING_PRESENCE_OCCUPANCY_ATTACK_ALPHA 0.85f
#define SENSING_PRESENCE_RELEASE_ALPHA 0.18f
#define SENSING_PRESENCE_QUIET_RELEASE_ALPHA 0.36f
#define SENSING_PRESENCE_QUIET_RELEASE_MOTION_MAX 0.20f
#define SENSING_RESIDUAL_REFERENCE_MOTION_MAX 0.15f
#define SENSING_RESIDUAL_REFERENCE_IMPACT_MAX 0.25f
#define SENSING_RESIDUAL_REFERENCE_RISE_ALPHA 0.02f
#define SENSING_RESIDUAL_REFERENCE_FALL_ALPHA 0.10f
#define SENSING_RSSI_EMA_ALPHA 0.2f
#define SENSING_OCCUPANCY_REFERENCE_ALPHA 0.0015f
#define SENSING_OCCUPANCY_STATIC_REBASE_ALPHA 0.02f
#define SENSING_OCCUPANCY_STATIC_REBASE_DELAY_US UINT32_C(2500000)
#define SENSING_OCCUPANCY_STATIC_REBASE_RESIDUAL_MAX 0.15f
#define SENSING_OCCUPANCY_STATIC_REBASE_IMPACT_MAX 0.20f
#define SENSING_OCCUPANCY_STATIC_REBASE_MOTION_MAX 0.15f
#define SENSING_OCCUPANCY_STATIC_REBASE_NOISY_IMPACT_MAX 0.45f
#define SENSING_OCCUPANCY_ENTER_DELTA 2.25f
#define SENSING_OCCUPANCY_EXIT_DELTA 1.0f
#define SENSING_OCCUPANCY_PRESENCE_SCALE 1.75f
#define SENSING_OCCUPANCY_HINT_GAIN 0.20f
#define SENSING_OCCUPANCY_CONFIRMED_FLOOR 0.80f
#define SENSING_OCCUPANCY_CONFIRMED_GAIN 0.55f
#define SENSING_OCCUPANCY_DEBOUNCE_US UINT32_C(300000)
#define SENSING_OCCUPANCY_MAX_FRAME_GAP_US UINT32_C(100000)
#define SENSING_PI 3.14159265358979323846f
#define SENSING_TWO_PI (2.0f * SENSING_PI)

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
    return 2;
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
    sensing_stats_push(&calibrator->rssi, (float)frame->rssi);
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
    calibration->baseline_rssi = sensing_stats_mean(&calibrator->rssi);
    return true;
}

static float sensing_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    return value >= 1.0f ? 1.0f : value;
}

static bool sensing_pipeline_calibration_is_valid(const sensing_calibration_t *calibration)
{
    if (calibration == NULL || calibration->count != SENSING_SELECTED_SUBCARRIERS) {
        return false;
    }
    if (!isfinite(calibration->baseline_rssi) ||
        calibration->baseline_rssi < -95.0f ||
        calibration->baseline_rssi > -10.0f) {
        return false;
    }

    for (size_t index = 0; index < calibration->count; index++) {
        if (calibration->indices[index] >= SENSING_MAX_SUBCARRIERS ||
            !isfinite(calibration->baseline_mean[index]) ||
            !isfinite(calibration->baseline_stddev[index]) ||
            !(calibration->baseline_stddev[index] > 0.0f)) {
            return false;
        }
        if (index > 0 &&
            calibration->indices[index] - calibration->indices[index - 1] < 2) {
            return false;
        }
    }
    return true;
}

static bool sensing_pipeline_frame_is_usable(const sensing_pipeline_t *pipeline,
                                             const sensing_csi_frame_t *frame)
{
    if (!sensing_frame_is_valid(frame)) {
        return false;
    }

    const size_t subcarrier_count = frame->csi_len / 2;
    for (size_t index = 0; index < pipeline->calibration.count; index++) {
        if (pipeline->calibration.indices[index] >= subcarrier_count) {
            return false;
        }
    }
    return true;
}

static void sensing_pipeline_update_quality(sensing_pipeline_t *pipeline)
{
    const float quality = pipeline->total_pushes == 0
                              ? 0.0f
                              : (float)((double)pipeline->valid_pushes /
                                        (double)pipeline->total_pushes);

    pipeline->feature.quality_score = sensing_clamp_score(quality);
    pipeline->feature.loss_rate = sensing_clamp_score(1.0f - quality);
}

static void sensing_ring_push(float *values,
                              size_t capacity,
                              size_t *count,
                              size_t *next,
                              float value)
{
    values[*next] = value;
    *next = (*next + 1) % capacity;
    if (*count < capacity) {
        (*count)++;
    }
}

static float sensing_pipeline_raw_distance(sensing_pipeline_t *pipeline,
                                           const sensing_csi_frame_t *frame)
{
    float signed_z_scores[SENSING_SELECTED_SUBCARRIERS];
    float sorted_z_scores[SENSING_SELECTED_SUBCARRIERS];
    float sum = 0.0f;
    float sum_squares = 0.0f;

    for (size_t index = 0; index < pipeline->calibration.count; index++) {
        const size_t csi_index = pipeline->calibration.indices[index] * 2;
        const float amplitude = sensing_iq_amplitude(frame->csi[csi_index],
                                                     frame->csi[csi_index + 1]);
        float signed_z_score =
            (amplitude - pipeline->calibration.baseline_mean[index]) /
            pipeline->calibration.baseline_stddev[index];

        if (signed_z_score > SENSING_Z_SCORE_CLIP) {
            signed_z_score = SENSING_Z_SCORE_CLIP;
        } else if (signed_z_score < -SENSING_Z_SCORE_CLIP) {
            signed_z_score = -SENSING_Z_SCORE_CLIP;
        }
        signed_z_scores[index] = signed_z_score;
        sorted_z_scores[index] = signed_z_score;
        const float z_score = fabsf(signed_z_score);
        sum += z_score;
        sum_squares += z_score * z_score;
    }

    const float count = (float)pipeline->calibration.count;
    const float mean = sum / count;
    const float variance = fmaxf(0.0f, sum_squares / count - mean * mean);
    const float spatial_cv = mean > SENSING_CALIBRATION_MEAN_EPSILON
                                 ? sqrtf(variance) / mean
                                 : 0.0f;

    sensing_sort_floats(sorted_z_scores, pipeline->calibration.count);
    const size_t upper_middle = pipeline->calibration.count / 2;
    const float common_mode =
        pipeline->calibration.count % 2 == 0
            ? (sorted_z_scores[upper_middle - 1] + sorted_z_scores[upper_middle]) * 0.5f
            : sorted_z_scores[upper_middle];
    float residual_sum = 0.0f;
    for (size_t index = 0; index < pipeline->calibration.count; index++) {
        residual_sum += fabsf(signed_z_scores[index] - common_mode);
    }

    pipeline->latest_spatial_cv = isfinite(spatial_cv) ? spatial_cv : 0.0f;
    pipeline->latest_common_mode = isfinite(common_mode) ? common_mode : 0.0f;
    pipeline->latest_spatial_residual =
        isfinite(residual_sum) ? residual_sum / count : 0.0f;
    return mean;
}

static float sensing_pipeline_filtered_distance(const sensing_pipeline_t *pipeline,
                                                float current_distance)
{
    float values[SENSING_HAMPEL_MAX_WINDOW];
    size_t prior_count = pipeline->fast_count;

    if (prior_count % 2 != 0) {
        prior_count--;
    }
    const size_t center = prior_count / 2;
    const size_t first = (pipeline->fast_next + SENSING_FAST_WINDOW - prior_count) %
                         SENSING_FAST_WINDOW;

    for (size_t index = 0; index < prior_count; index++) {
        const size_t target = index < center ? index : index + 1;
        values[target] = pipeline->fast_distance[(first + index) % SENSING_FAST_WINDOW];
    }
    values[center] = current_distance;
    return sensing_hampel_center(values, prior_count + 1, SENSING_HAMPEL_THRESHOLD);
}

static float sensing_pipeline_filtered_spatial_residual(sensing_pipeline_t *pipeline,
                                                        float current_residual)
{
    float values[SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW];

    sensing_ring_push(pipeline->spatial_residual_filter,
                      SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW,
                      &pipeline->spatial_residual_filter_count,
                      &pipeline->spatial_residual_filter_next,
                      current_residual);
    if (pipeline->spatial_residual_filter_count <
        SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW) {
        return current_residual;
    }

    const size_t first = pipeline->spatial_residual_filter_next;
    for (size_t index = 0; index < SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW;
         index++) {
        values[index] =
            pipeline->spatial_residual_filter
                [(first + index) % SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW];
    }
    sensing_sort_floats(values, SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW);
    return values[SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW / 2];
}

static float sensing_pipeline_phase_acceleration(sensing_pipeline_t *pipeline,
                                                 const sensing_csi_frame_t *frame)
{
    const size_t csi_index = pipeline->calibration.indices[0] * 2;
    const float phase = atan2f((float)frame->csi[csi_index],
                              (float)frame->csi[csi_index + 1]);
    float acceleration = 0.0f;

    if (!pipeline->has_phase) {
        pipeline->previous_phase = phase;
        pipeline->unwrapped_phase = phase;
        pipeline->has_phase = true;
        return 0.0f;
    }

    float phase_delta = phase - pipeline->previous_phase;
    while (phase_delta > SENSING_PI) {
        phase_delta -= SENSING_TWO_PI;
    }
    while (phase_delta < -SENSING_PI) {
        phase_delta += SENSING_TWO_PI;
    }

    const float previous_unwrapped = pipeline->unwrapped_phase;
    pipeline->unwrapped_phase += phase_delta;
    const float velocity = pipeline->unwrapped_phase - previous_unwrapped;
    if (pipeline->has_phase_velocity) {
        acceleration = velocity - pipeline->previous_phase_velocity;
    } else {
        pipeline->has_phase_velocity = true;
    }

    pipeline->previous_phase = phase;
    pipeline->previous_phase_velocity = velocity;
    return fabsf(acceleration);
}

static float sensing_ring_peak(const float *values, size_t capacity, size_t count, size_t next)
{
    float peak = 0.0f;
    const size_t first = (next + capacity - count) % capacity;

    for (size_t index = 0; index < count; index++) {
        const float value = fabsf(values[(first + index) % capacity]);
        if (value > peak) {
            peak = value;
        }
    }
    return peak;
}

static float sensing_ring_adjacent_peak(const float *values,
                                        size_t capacity,
                                        size_t count,
                                        size_t next)
{
    if (count < 2) {
        return 0.0f;
    }

    const size_t first = (next + capacity - count) % capacity;
    float previous = values[first];
    float peak = 0.0f;

    for (size_t index = 1; index < count; index++) {
        const float current = values[(first + index) % capacity];
        const float delta = fabsf(current - previous);

        if (delta > peak) {
            peak = delta;
        }
        previous = current;
    }
    return peak;
}

static float sensing_pipeline_occupancy_presence(const sensing_pipeline_t *pipeline)
{
    const float absolute_delta = fabsf(pipeline->feature.rssi_delta);
    const float delta_margin = absolute_delta - SENSING_OCCUPANCY_EXIT_DELTA;
    const float occupancy_delta_score =
        sensing_clamp_score(delta_margin / SENSING_OCCUPANCY_PRESENCE_SCALE);
    const float hinted_presence = occupancy_delta_score * SENSING_OCCUPANCY_HINT_GAIN;

    if (!pipeline->static_occupied) {
        return hinted_presence;
    }

    const float confirmed_presence =
        fmaxf(occupancy_delta_score, SENSING_OCCUPANCY_CONFIRMED_FLOOR) *
        SENSING_OCCUPANCY_CONFIRMED_GAIN;
    return sensing_clamp_score(fmaxf(hinted_presence, confirmed_presence));
}

static void sensing_pipeline_update_activity(sensing_pipeline_t *pipeline)
{
    float sum = 0.0f;
    float sum_squares = 0.0f;
    float delta_sum = 0.0f;
    float previous = 0.0f;
    const size_t first = (pipeline->medium_next + SENSING_MEDIUM_WINDOW -
                          pipeline->medium_count) %
                         SENSING_MEDIUM_WINDOW;

    for (size_t index = 0; index < pipeline->medium_count; index++) {
        const float value =
            pipeline->medium_spatial_residual[(first + index) % SENSING_MEDIUM_WINDOW];
        sum += value;
        sum_squares += value * value;
        if (index > 0) {
            delta_sum += fabsf(value - previous);
        }
        previous = value;
    }

    const float count = (float)pipeline->medium_count;
    const float mean = pipeline->medium_count == 0 ? 0.0f : sum / count;
    const float variance = pipeline->medium_count < 2
                               ? 0.0f
                               : fmaxf(0.0f, sum_squares / count - mean * mean);
    const float mean_delta = pipeline->medium_count < 2
                                 ? 0.0f
                                 : delta_sum / (float)(pipeline->medium_count - 1);
    const float delta_score = sensing_clamp_score(mean_delta / SENSING_MOTION_DELTA_SCALE);
    const float variance_score =
        sensing_clamp_score(sqrtf(variance) / SENSING_MOTION_STDDEV_SCALE);
    const float motion = fmaxf(delta_score, variance_score);
    const bool reference_quiet =
        pipeline->medium_count >= SENSING_MEDIUM_WINDOW &&
        motion <= SENSING_RESIDUAL_REFERENCE_MOTION_MAX &&
        pipeline->feature.impact_score <= SENSING_RESIDUAL_REFERENCE_IMPACT_MAX;

    if (!pipeline->has_spatial_residual_reference && reference_quiet) {
        pipeline->spatial_residual_reference = mean;
        pipeline->has_spatial_residual_reference = true;
    } else if (pipeline->has_spatial_residual_reference && reference_quiet) {
        const float alpha = mean > pipeline->spatial_residual_reference
                                ? SENSING_RESIDUAL_REFERENCE_RISE_ALPHA
                                : SENSING_RESIDUAL_REFERENCE_FALL_ALPHA;
        pipeline->spatial_residual_reference +=
            alpha * (mean - pipeline->spatial_residual_reference);
    }

    const float spatial_residual_reference =
        pipeline->has_spatial_residual_reference
            ? pipeline->spatial_residual_reference
            : 0.0f;
    const float residual_above_reference =
        fmaxf(0.0f, mean - spatial_residual_reference);
    const float residual_presence = sensing_clamp_score(
        residual_above_reference / SENSING_PRESENCE_RESIDUAL_SCALE);

    pipeline->feature.motion_score = sensing_clamp_score(motion);
    const float dynamic_presence =
        sensing_clamp_score(SENSING_PRESENCE_RESIDUAL_WEIGHT * residual_presence +
                            SENSING_PRESENCE_MOTION_WEIGHT * motion);
    const float occupancy_presence = sensing_pipeline_occupancy_presence(pipeline);
    const float target_presence = fmaxf(dynamic_presence, occupancy_presence);

    if (!pipeline->has_smoothed_presence) {
        pipeline->smoothed_presence = target_presence;
        pipeline->has_smoothed_presence = true;
    } else {
        const bool quiet_release =
            target_presence < pipeline->smoothed_presence &&
            motion < SENSING_PRESENCE_QUIET_RELEASE_MOTION_MAX &&
            pipeline->feature.impact_score < SENSING_OCCUPANCY_STATIC_REBASE_IMPACT_MAX;
        const float alpha = target_presence > pipeline->smoothed_presence
                                ? (pipeline->static_occupied &&
                                           occupancy_presence >= dynamic_presence
                                       ? SENSING_PRESENCE_OCCUPANCY_ATTACK_ALPHA
                                       : SENSING_PRESENCE_ATTACK_ALPHA)
                                : (quiet_release ? SENSING_PRESENCE_QUIET_RELEASE_ALPHA
                                                 : SENSING_PRESENCE_RELEASE_ALPHA);
        pipeline->smoothed_presence += alpha * (target_presence - pipeline->smoothed_presence);
    }
    pipeline->feature.presence_score = sensing_clamp_score(pipeline->smoothed_presence);
}

static bool sensing_pipeline_static_rssi_can_rebase(
    const sensing_pipeline_t *pipeline)
{
    const float absolute_delta = fabsf(pipeline->feature.rssi_delta);
    const bool can_start = absolute_delta >= SENSING_OCCUPANCY_ENTER_DELTA;
    const bool can_continue =
        pipeline->occupancy_static_rebase_active &&
        absolute_delta > SENSING_OCCUPANCY_EXIT_DELTA;
    const bool calm_link =
        pipeline->latest_spatial_residual <=
            SENSING_OCCUPANCY_STATIC_REBASE_RESIDUAL_MAX &&
        pipeline->feature.impact_score <=
            SENSING_OCCUPANCY_STATIC_REBASE_IMPACT_MAX;
    const bool quiet_noisy_link =
        pipeline->feature.motion_score <= SENSING_OCCUPANCY_STATIC_REBASE_MOTION_MAX &&
        pipeline->feature.impact_score <=
            SENSING_OCCUPANCY_STATIC_REBASE_NOISY_IMPACT_MAX;

    return pipeline->static_occupied &&
           (can_start || can_continue) &&
           (calm_link || quiet_noisy_link);
}

static void sensing_pipeline_update_static_occupancy(sensing_pipeline_t *pipeline,
                                                     const sensing_csi_frame_t *frame)
{
    const float rssi = (float)frame->rssi;

    if (!pipeline->has_filtered_rssi) {
        pipeline->filtered_rssi = rssi;
        pipeline->has_filtered_rssi = true;
    } else {
        pipeline->filtered_rssi += SENSING_RSSI_EMA_ALPHA * (rssi - pipeline->filtered_rssi);
    }
    pipeline->feature.rssi_delta = pipeline->filtered_rssi - pipeline->occupancy_rssi_reference;

    if (pipeline->has_occupancy_timestamp &&
        frame->timestamp_us - pipeline->occupancy_last_timestamp_us >
            SENSING_OCCUPANCY_MAX_FRAME_GAP_US) {
        pipeline->occupancy_candidate_active = false;
    }
    pipeline->occupancy_last_timestamp_us = frame->timestamp_us;
    pipeline->has_occupancy_timestamp = true;

    const float absolute_delta = fabsf(pipeline->feature.rssi_delta);
    const bool candidate_state =
        pipeline->static_occupied ? !(absolute_delta <= SENSING_OCCUPANCY_EXIT_DELTA)
                                  : absolute_delta >= SENSING_OCCUPANCY_ENTER_DELTA;

    if (candidate_state == pipeline->static_occupied) {
        pipeline->occupancy_candidate_active = false;
        if (!pipeline->static_occupied) {
            pipeline->occupancy_static_rebase_active = false;
            pipeline->occupancy_rssi_reference +=
                SENSING_OCCUPANCY_REFERENCE_ALPHA * pipeline->feature.rssi_delta;
            pipeline->feature.rssi_delta =
                pipeline->filtered_rssi - pipeline->occupancy_rssi_reference;
        } else if (sensing_pipeline_static_rssi_can_rebase(pipeline)) {
            if (!pipeline->occupancy_static_rebase_active) {
                pipeline->occupancy_static_rebase_active = true;
                pipeline->occupancy_static_rebase_start_us = frame->timestamp_us;
            } else if (frame->timestamp_us -
                           pipeline->occupancy_static_rebase_start_us >=
                       SENSING_OCCUPANCY_STATIC_REBASE_DELAY_US) {
                pipeline->occupancy_rssi_reference +=
                    SENSING_OCCUPANCY_STATIC_REBASE_ALPHA *
                    pipeline->feature.rssi_delta;
                pipeline->feature.rssi_delta =
                    pipeline->filtered_rssi - pipeline->occupancy_rssi_reference;
                if (fabsf(pipeline->feature.rssi_delta) <=
                    SENSING_OCCUPANCY_EXIT_DELTA) {
                    pipeline->static_occupied = false;
                    pipeline->occupancy_static_rebase_active = false;
                }
            }
        } else {
            pipeline->occupancy_static_rebase_active = false;
        }
        return;
    }
    if (!pipeline->occupancy_candidate_active ||
        pipeline->occupancy_candidate_state != candidate_state) {
        pipeline->occupancy_candidate_active = true;
        pipeline->occupancy_candidate_state = candidate_state;
        pipeline->occupancy_candidate_start_us = frame->timestamp_us;
        return;
    }
    if (frame->timestamp_us - pipeline->occupancy_candidate_start_us >=
        SENSING_OCCUPANCY_DEBOUNCE_US) {
        pipeline->static_occupied = candidate_state;
        pipeline->occupancy_candidate_active = false;
    }
}

bool sensing_pipeline_init(sensing_pipeline_t *pipeline,
                           const sensing_calibration_t *calibration)
{
    if (pipeline == NULL) {
        return false;
    }
    memset(pipeline, 0, sizeof(*pipeline));
    if (!sensing_pipeline_calibration_is_valid(calibration)) {
        return false;
    }

    pipeline->calibration = *calibration;
    pipeline->occupancy_rssi_reference = calibration->baseline_rssi;
    pipeline->initialized = true;
    return true;
}

bool sensing_pipeline_push(sensing_pipeline_t *pipeline, const sensing_csi_frame_t *frame)
{
    if (pipeline == NULL || !pipeline->initialized) {
        return false;
    }

    pipeline->total_pushes++;
    if (!sensing_pipeline_frame_is_usable(pipeline, frame)) {
        sensing_pipeline_update_quality(pipeline);
        return false;
    }
    pipeline->valid_pushes++;
    sensing_pipeline_update_quality(pipeline);

    const float raw_distance = sensing_pipeline_raw_distance(pipeline, frame);
    const float filtered_distance = sensing_pipeline_filtered_distance(pipeline, raw_distance);
    const float phase_acceleration = sensing_pipeline_phase_acceleration(pipeline, frame);
    const float filtered_spatial_residual =
        sensing_pipeline_filtered_spatial_residual(
            pipeline,
            pipeline->latest_spatial_residual);
    pipeline->latest_spatial_residual = filtered_spatial_residual;

    pipeline->fast_distance[pipeline->fast_next] = raw_distance;
    pipeline->fast_phase_acceleration[pipeline->fast_next] = phase_acceleration;
    pipeline->fast_common_mode[pipeline->fast_next] = pipeline->latest_common_mode;
    pipeline->fast_spatial_residual[pipeline->fast_next] = filtered_spatial_residual;
    pipeline->fast_next = (pipeline->fast_next + 1) % SENSING_FAST_WINDOW;
    if (pipeline->fast_count < SENSING_FAST_WINDOW) {
        pipeline->fast_count++;
    }
    const float distance_peak =
        sensing_ring_adjacent_peak(pipeline->fast_distance,
                                   SENSING_FAST_WINDOW,
                                   pipeline->fast_count,
                                   pipeline->fast_next);
    const float phase_peak =
        sensing_ring_peak(pipeline->fast_phase_acceleration,
                          SENSING_FAST_WINDOW,
                          pipeline->fast_count,
                          pipeline->fast_next);
    const float common_mode_peak =
        sensing_ring_adjacent_peak(pipeline->fast_common_mode,
                                   SENSING_FAST_WINDOW,
                                   pipeline->fast_count,
                                   pipeline->fast_next);
    const float spatial_residual_peak =
        sensing_ring_adjacent_peak(pipeline->fast_spatial_residual,
                                   SENSING_FAST_WINDOW,
                                   pipeline->fast_count,
                                   pipeline->fast_next);
    const float impact = spatial_residual_peak / SENSING_IMPACT_SPATIAL_SCALE;
    sensing_ring_push(pipeline->medium_spatial_residual,
                      SENSING_MEDIUM_WINDOW,
                      &pipeline->medium_count,
                      &pipeline->medium_next,
                      filtered_spatial_residual);

    pipeline->previous_raw_distance = raw_distance;
    pipeline->has_raw_distance = true;
    pipeline->feature.sequence = frame->sequence;
    pipeline->feature.timestamp_ms = frame->timestamp_us / 1000;
    pipeline->feature.baseline_distance = filtered_distance;
    pipeline->feature.phase_acceleration_peak = phase_peak;
    pipeline->feature.impact_score = sensing_clamp_score(impact);
    pipeline->diagnostic.distance_peak = distance_peak;
    pipeline->diagnostic.common_mode_peak = common_mode_peak;
    pipeline->diagnostic.spatial_residual_peak = spatial_residual_peak;
    sensing_pipeline_update_static_occupancy(pipeline, frame);
    sensing_pipeline_update_activity(pipeline);
    return true;
}

bool sensing_pipeline_get_feature(const sensing_pipeline_t *pipeline, sensing_feature_t *feature)
{
    if (pipeline == NULL || feature == NULL || !pipeline->initialized) {
        return false;
    }

    *feature = pipeline->feature;
    return true;
}

bool sensing_pipeline_get_diagnostic(const sensing_pipeline_t *pipeline,
                                     sensing_diagnostic_t *diagnostic)
{
    if (pipeline == NULL || diagnostic == NULL || !pipeline->initialized) {
        return false;
    }

    *diagnostic = pipeline->diagnostic;
    return true;
}

#ifndef SENSING_CORE_H
#define SENSING_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SENSING_MAX_CSI_BYTES 384
#define SENSING_MAX_SUBCARRIERS (SENSING_MAX_CSI_BYTES / 2)
#define SENSING_HAMPEL_MAX_WINDOW 31
#define SENSING_SELECTED_SUBCARRIERS 12
#define SENSING_MIN_CALIBRATION_FRAMES 100
#define SENSING_CALIBRATION_HISTOGRAM_BINS 64
#define SENSING_FAST_WINDOW 30
#define SENSING_MEDIUM_WINDOW 100
#define SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW 3

typedef struct {
    uint32_t sequence;
    uint32_t timestamp_us;
    int8_t rssi;
    int8_t noise_floor;
    uint16_t csi_len;
    bool first_word_invalid;
    uint8_t source_mac[6];
    int8_t csi[SENSING_MAX_CSI_BYTES];
} sensing_csi_frame_t;

typedef struct {
    uint32_t count;
    float mean;
    float m2;
} sensing_online_stats_t;

typedef struct {
    uint32_t valid_frames;
    uint16_t amplitude_histogram[SENSING_MAX_SUBCARRIERS]
                                [SENSING_CALIBRATION_HISTOGRAM_BINS];
    uint16_t sample_count[SENSING_MAX_SUBCARRIERS];
    uint16_t zero_iq_count[SENSING_MAX_SUBCARRIERS];
    uint16_t saturation_count[SENSING_MAX_SUBCARRIERS];
    sensing_online_stats_t rssi;
    uint16_t observed_subcarriers;
} sensing_calibrator_t;

typedef struct {
    uint8_t count;
    uint8_t indices[SENSING_SELECTED_SUBCARRIERS];
    float baseline_center_log[SENSING_SELECTED_SUBCARRIERS];
    float baseline_scale_log[SENSING_SELECTED_SUBCARRIERS];
    float baseline_rssi;
    uint16_t healthy_candidates;
    uint16_t rejected_dead;
    uint16_t rejected_saturated;
    uint16_t rejected_noisy;
} sensing_calibration_t;

typedef struct {
    uint32_t sequence;
    uint32_t timestamp_ms;
    float quality_score;
    float packet_rate;
    float loss_rate;
    float rssi_delta;
    float motion_score;
    float presence_score;
    float impact_score;
    float baseline_distance;
    float phase_acceleration_peak;
    uint16_t health_flags;
} sensing_feature_t;

typedef struct {
    float distance_peak;
    float common_mode_peak;
    float spatial_residual_peak;
} sensing_diagnostic_t;

typedef struct {
    sensing_calibration_t calibration;
    sensing_feature_t feature;
    sensing_diagnostic_t diagnostic;
    float fast_distance[SENSING_FAST_WINDOW];
    float fast_phase_acceleration[SENSING_FAST_WINDOW];
    float fast_common_mode[SENSING_FAST_WINDOW];
    float fast_spatial_residual[SENSING_FAST_WINDOW];
    float medium_spatial_residual[SENSING_MEDIUM_WINDOW];
    float spatial_residual_filter[SENSING_SPATIAL_RESIDUAL_FILTER_WINDOW];
    float latest_spatial_cv;
    float latest_common_mode;
    float latest_spatial_residual;
    uint64_t total_pushes;
    uint64_t valid_pushes;
    size_t fast_count;
    size_t fast_next;
    size_t medium_count;
    size_t medium_next;
    size_t spatial_residual_filter_count;
    size_t spatial_residual_filter_next;
    float previous_raw_distance;
    float previous_phase;
    float unwrapped_phase;
    float previous_phase_velocity;
    float filtered_rssi;
    float smoothed_presence;
    float occupancy_rssi_reference;
    float spatial_residual_reference;
    uint32_t occupancy_candidate_start_us;
    uint32_t occupancy_last_timestamp_us;
    uint32_t occupancy_static_rebase_start_us;
    bool initialized;
    bool has_raw_distance;
    bool has_phase;
    bool has_phase_velocity;
    bool has_filtered_rssi;
    bool has_smoothed_presence;
    bool has_spatial_residual_reference;
    bool static_occupied;
    bool occupancy_candidate_active;
    bool occupancy_candidate_state;
    bool has_occupancy_timestamp;
    bool occupancy_static_rebase_active;
} sensing_pipeline_t;

int sensing_core_api_version(void);
bool sensing_frame_is_valid(const sensing_csi_frame_t *frame);
float sensing_iq_amplitude(int8_t imaginary, int8_t real);
void sensing_stats_push(sensing_online_stats_t *stats, float value);
float sensing_stats_mean(const sensing_online_stats_t *stats);
float sensing_stats_variance(const sensing_online_stats_t *stats);
float sensing_hampel_center(const float *values, size_t length, float threshold);
void sensing_calibrator_init(sensing_calibrator_t *calibrator);
bool sensing_calibrator_push(sensing_calibrator_t *calibrator, const sensing_csi_frame_t *frame);
bool sensing_calibrator_finalize(const sensing_calibrator_t *calibrator,
                                 sensing_calibration_t *calibration);
bool sensing_pipeline_init(sensing_pipeline_t *pipeline,
                           const sensing_calibration_t *calibration);
bool sensing_pipeline_push(sensing_pipeline_t *pipeline, const sensing_csi_frame_t *frame);
bool sensing_pipeline_get_feature(const sensing_pipeline_t *pipeline, sensing_feature_t *feature);
bool sensing_pipeline_get_diagnostic(const sensing_pipeline_t *pipeline,
                                     sensing_diagnostic_t *diagnostic);

#endif

#ifndef SENSING_CORE_H
#define SENSING_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SENSING_MAX_CSI_BYTES 384
#define SENSING_MAX_SUBCARRIERS (SENSING_MAX_CSI_BYTES / 2)
#define SENSING_HAMPEL_MAX_WINDOW 31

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

int sensing_core_api_version(void);
bool sensing_frame_is_valid(const sensing_csi_frame_t *frame);
float sensing_iq_amplitude(int8_t imaginary, int8_t real);
void sensing_stats_push(sensing_online_stats_t *stats, float value);
float sensing_stats_mean(const sensing_online_stats_t *stats);
float sensing_stats_variance(const sensing_online_stats_t *stats);
float sensing_hampel_center(const float *values, size_t length, float threshold);

#endif

#ifndef FEATURE_PROTOCOL_H
#define FEATURE_PROTOCOL_H

#include "sensing_core.h"

#include <stddef.h>
#include <stdint.h>

#define FEATURE_PROTOCOL_VERSION 1
#define FEATURE_PROTOCOL_V1_PACKET_SIZE 30U

typedef enum {
    FEATURE_PROTOCOL_OK = 0,
    FEATURE_PROTOCOL_INVALID_ARGUMENT,
    FEATURE_PROTOCOL_BAD_LENGTH,
    FEATURE_PROTOCOL_BAD_CRC,
    FEATURE_PROTOCOL_BAD_VERSION
} feature_protocol_status_t;

typedef struct __attribute__((packed)) {
    uint8_t version;
    uint8_t node_id;
    uint16_t sequence;
    uint32_t timestamp_ms;
    uint16_t quality_q15;
    uint16_t packet_rate_q8_8;
    uint16_t loss_rate_q15;
    int16_t rssi_delta_q8_8;
    uint16_t motion_q15;
    uint16_t presence_q15;
    uint16_t impact_q15;
    uint16_t baseline_distance_q8_8;
    uint16_t phase_accel_q8_8;
    uint16_t health_flags;
    uint16_t crc16;
} feature_packet_v1_t;

_Static_assert(sizeof(feature_packet_v1_t) == FEATURE_PROTOCOL_V1_PACKET_SIZE,
               "feature packet v1 layout changed");
_Static_assert(sizeof(feature_packet_v1_t) <= 64, "feature packet must fit in 64 bytes");

/* Multi-byte fields are little-endian; CRC covers every byte before crc16. */
uint16_t feature_protocol_crc16_ccitt_false(const uint8_t *data, size_t length);
feature_protocol_status_t feature_protocol_encode(uint8_t node_id,
                                                  const sensing_feature_t *feature,
                                                  uint8_t *packet,
                                                  size_t packet_length);
feature_protocol_status_t feature_protocol_decode(const uint8_t *packet,
                                                  size_t packet_length,
                                                  uint8_t *node_id,
                                                  sensing_feature_t *feature);

#endif

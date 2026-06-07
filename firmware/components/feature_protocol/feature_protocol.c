#include "feature_protocol.h"

#include <math.h>
#include <string.h>

#define FEATURE_PROTOCOL_CRC_INIT UINT16_C(0xffff)
#define FEATURE_PROTOCOL_CRC_POLYNOMIAL UINT16_C(0x1021)
#define FEATURE_PROTOCOL_Q15_MAX UINT16_C(32767)
#define FEATURE_PROTOCOL_Q8_8_SCALE 256.0f
#define FEATURE_PROTOCOL_UQ8_8_MAX (65535.0f / FEATURE_PROTOCOL_Q8_8_SCALE)
#define FEATURE_PROTOCOL_SQ8_8_MIN (-128.0f)
#define FEATURE_PROTOCOL_SQ8_8_MAX (32767.0f / FEATURE_PROTOCOL_Q8_8_SCALE)

_Static_assert(offsetof(feature_packet_v1_t, crc16) + sizeof(uint16_t) ==
                   sizeof(feature_packet_v1_t),
               "crc16 must be the final packet field");

static void feature_protocol_write_u16(uint8_t *packet, size_t offset, uint16_t value)
{
    packet[offset] = (uint8_t)(value & UINT16_C(0x00ff));
    packet[offset + 1] = (uint8_t)(value >> 8);
}

static void feature_protocol_write_i16(uint8_t *packet, size_t offset, int16_t value)
{
    feature_protocol_write_u16(packet, offset, (uint16_t)value);
}

static void feature_protocol_write_u32(uint8_t *packet, size_t offset, uint32_t value)
{
    packet[offset] = (uint8_t)(value & UINT32_C(0x000000ff));
    packet[offset + 1] = (uint8_t)((value >> 8) & UINT32_C(0x000000ff));
    packet[offset + 2] = (uint8_t)((value >> 16) & UINT32_C(0x000000ff));
    packet[offset + 3] = (uint8_t)(value >> 24);
}

static uint16_t feature_protocol_read_u16(const uint8_t *packet, size_t offset)
{
    return (uint16_t)((uint16_t)packet[offset] |
                      (uint16_t)((uint16_t)packet[offset + 1] << 8));
}

static int16_t feature_protocol_read_i16(const uint8_t *packet, size_t offset)
{
    const uint16_t value = feature_protocol_read_u16(packet, offset);

    if (value <= INT16_MAX) {
        return (int16_t)value;
    }
    return (int16_t)(-1 - (int16_t)(UINT16_MAX - value));
}

static uint32_t feature_protocol_read_u32(const uint8_t *packet, size_t offset)
{
    return (uint32_t)packet[offset] |
           ((uint32_t)packet[offset + 1] << 8) |
           ((uint32_t)packet[offset + 2] << 16) |
           ((uint32_t)packet[offset + 3] << 24);
}

static uint16_t feature_protocol_quantize_q15(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0;
    }
    if (value >= 1.0f) {
        return FEATURE_PROTOCOL_Q15_MAX;
    }
    return (uint16_t)(value * (float)FEATURE_PROTOCOL_Q15_MAX + 0.5f);
}

static uint16_t feature_protocol_quantize_uq8_8(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0;
    }
    if (value >= FEATURE_PROTOCOL_UQ8_8_MAX) {
        return UINT16_MAX;
    }
    return (uint16_t)(value * FEATURE_PROTOCOL_Q8_8_SCALE + 0.5f);
}

static int16_t feature_protocol_quantize_sq8_8(float value)
{
    if (!isfinite(value)) {
        return 0;
    }
    if (value <= FEATURE_PROTOCOL_SQ8_8_MIN) {
        return INT16_MIN;
    }
    if (value >= FEATURE_PROTOCOL_SQ8_8_MAX) {
        return INT16_MAX;
    }
    return (int16_t)lroundf(value * FEATURE_PROTOCOL_Q8_8_SCALE);
}

uint16_t feature_protocol_crc16_ccitt_false(const uint8_t *data, size_t length)
{
    uint16_t crc = FEATURE_PROTOCOL_CRC_INIT;

    if (data == NULL && length != 0) {
        return 0;
    }

    for (size_t index = 0; index < length; index++) {
        crc ^= (uint16_t)((uint16_t)data[index] << 8);
        for (uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc & UINT16_C(0x8000)) != 0
                      ? (uint16_t)((crc << 1) ^ FEATURE_PROTOCOL_CRC_POLYNOMIAL)
                      : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

feature_protocol_status_t feature_protocol_encode(uint8_t node_id,
                                                  const sensing_feature_t *feature,
                                                  uint8_t *packet,
                                                  size_t packet_length)
{
    if (feature == NULL || packet == NULL) {
        return FEATURE_PROTOCOL_INVALID_ARGUMENT;
    }
    if (packet_length != FEATURE_PROTOCOL_V1_PACKET_SIZE) {
        return FEATURE_PROTOCOL_BAD_LENGTH;
    }

    memset(packet, 0, packet_length);
    packet[offsetof(feature_packet_v1_t, version)] = FEATURE_PROTOCOL_VERSION;
    packet[offsetof(feature_packet_v1_t, node_id)] = node_id;
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, sequence),
                               (uint16_t)feature->sequence);
    feature_protocol_write_u32(packet,
                               offsetof(feature_packet_v1_t, timestamp_ms),
                               feature->timestamp_ms);
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, quality_q15),
                               feature_protocol_quantize_q15(feature->quality_score));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, packet_rate_q8_8),
                               feature_protocol_quantize_uq8_8(feature->packet_rate));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, loss_rate_q15),
                               feature_protocol_quantize_q15(feature->loss_rate));
    feature_protocol_write_i16(packet,
                               offsetof(feature_packet_v1_t, rssi_delta_q8_8),
                               feature_protocol_quantize_sq8_8(feature->rssi_delta));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, motion_q15),
                               feature_protocol_quantize_q15(feature->motion_score));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, presence_q15),
                               feature_protocol_quantize_q15(feature->presence_score));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, impact_q15),
                               feature_protocol_quantize_q15(feature->impact_score));
    feature_protocol_write_u16(
        packet,
        offsetof(feature_packet_v1_t, baseline_distance_q8_8),
        feature_protocol_quantize_uq8_8(feature->baseline_distance));
    feature_protocol_write_u16(
        packet,
        offsetof(feature_packet_v1_t, phase_accel_q8_8),
        feature_protocol_quantize_uq8_8(feature->phase_acceleration_peak));
    feature_protocol_write_u16(packet,
                               offsetof(feature_packet_v1_t, health_flags),
                               feature->health_flags);

    const size_t crc_offset = offsetof(feature_packet_v1_t, crc16);
    feature_protocol_write_u16(packet,
                               crc_offset,
                               feature_protocol_crc16_ccitt_false(packet, crc_offset));
    return FEATURE_PROTOCOL_OK;
}

feature_protocol_status_t feature_protocol_decode(const uint8_t *packet,
                                                  size_t packet_length,
                                                  uint8_t *node_id,
                                                  sensing_feature_t *feature)
{
    if (packet == NULL || node_id == NULL || feature == NULL) {
        return FEATURE_PROTOCOL_INVALID_ARGUMENT;
    }
    if (packet_length != FEATURE_PROTOCOL_V1_PACKET_SIZE) {
        return FEATURE_PROTOCOL_BAD_LENGTH;
    }

    const size_t crc_offset = offsetof(feature_packet_v1_t, crc16);
    const uint16_t expected_crc = feature_protocol_read_u16(packet, crc_offset);
    if (feature_protocol_crc16_ccitt_false(packet, crc_offset) != expected_crc) {
        return FEATURE_PROTOCOL_BAD_CRC;
    }
    if (packet[offsetof(feature_packet_v1_t, version)] != FEATURE_PROTOCOL_VERSION) {
        return FEATURE_PROTOCOL_BAD_VERSION;
    }

    sensing_feature_t decoded = {0};
    decoded.sequence =
        feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, sequence));
    decoded.timestamp_ms =
        feature_protocol_read_u32(packet, offsetof(feature_packet_v1_t, timestamp_ms));
    decoded.quality_score =
        (float)feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, quality_q15)) /
        (float)FEATURE_PROTOCOL_Q15_MAX;
    decoded.packet_rate =
        (float)feature_protocol_read_u16(packet,
                                        offsetof(feature_packet_v1_t, packet_rate_q8_8)) /
        FEATURE_PROTOCOL_Q8_8_SCALE;
    decoded.loss_rate =
        (float)feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, loss_rate_q15)) /
        (float)FEATURE_PROTOCOL_Q15_MAX;
    decoded.rssi_delta =
        (float)feature_protocol_read_i16(packet,
                                        offsetof(feature_packet_v1_t, rssi_delta_q8_8)) /
        FEATURE_PROTOCOL_Q8_8_SCALE;
    decoded.motion_score =
        (float)feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, motion_q15)) /
        (float)FEATURE_PROTOCOL_Q15_MAX;
    decoded.presence_score =
        (float)feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, presence_q15)) /
        (float)FEATURE_PROTOCOL_Q15_MAX;
    decoded.impact_score =
        (float)feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, impact_q15)) /
        (float)FEATURE_PROTOCOL_Q15_MAX;
    decoded.baseline_distance =
        (float)feature_protocol_read_u16(
            packet,
            offsetof(feature_packet_v1_t, baseline_distance_q8_8)) /
        FEATURE_PROTOCOL_Q8_8_SCALE;
    decoded.phase_acceleration_peak =
        (float)feature_protocol_read_u16(packet,
                                        offsetof(feature_packet_v1_t, phase_accel_q8_8)) /
        FEATURE_PROTOCOL_Q8_8_SCALE;
    decoded.health_flags =
        feature_protocol_read_u16(packet, offsetof(feature_packet_v1_t, health_flags));

    *node_id = packet[offsetof(feature_packet_v1_t, node_id)];
    *feature = decoded;
    return FEATURE_PROTOCOL_OK;
}

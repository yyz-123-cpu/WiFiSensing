#include "feature_protocol.h"
#include "test_common.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define TEST_Q15_TOLERANCE (1.0f / 32767.0f + 0.00001f)
#define TEST_Q8_8_TOLERANCE (1.0f / 256.0f + 0.00001f)

static sensing_feature_t test_feature(void)
{
    sensing_feature_t feature = {0};

    feature.sequence = 54321;
    feature.timestamp_ms = UINT32_C(0x89abcdef);
    feature.quality_score = 0.75f;
    feature.packet_rate = 12.5f;
    feature.loss_rate = 0.125f;
    feature.rssi_delta = -7.25f;
    feature.motion_score = 0.6f;
    feature.presence_score = 0.8f;
    feature.impact_score = 0.9f;
    feature.baseline_distance = 3.75f;
    feature.phase_acceleration_peak = 1.5f;
    feature.health_flags = UINT16_C(0xa55a);
    return feature;
}

static void test_write_le16(uint8_t *bytes, size_t offset, uint16_t value)
{
    bytes[offset] = (uint8_t)(value & UINT16_C(0x00ff));
    bytes[offset + 1] = (uint8_t)(value >> 8);
}

static uint16_t test_read_le16(const uint8_t *bytes, size_t offset)
{
    return (uint16_t)((uint16_t)bytes[offset] |
                      (uint16_t)((uint16_t)bytes[offset + 1] << 8));
}

static void test_round_trip_preserves_feature_within_quantization_tolerance(void)
{
    const sensing_feature_t feature = test_feature();
    sensing_feature_t decoded = {0};
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    uint8_t node_id = 0;

    TEST_ASSERT_TRUE(sizeof(feature_packet_v1_t) <= 64);
    TEST_ASSERT_EQUAL_INT(sizeof(feature_packet_v1_t), FEATURE_PROTOCOL_V1_PACKET_SIZE);
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));

    TEST_ASSERT_EQUAL_INT(2, node_id);
    TEST_ASSERT_EQUAL_INT(feature.sequence, decoded.sequence);
    TEST_ASSERT_EQUAL_INT(feature.timestamp_ms, decoded.timestamp_ms);
    TEST_ASSERT_EQUAL_INT(feature.health_flags, decoded.health_flags);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE,
                             feature.quality_score,
                             decoded.quality_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, feature.packet_rate, decoded.packet_rate);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, feature.loss_rate, decoded.loss_rate);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, feature.rssi_delta, decoded.rssi_delta);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, feature.motion_score, decoded.motion_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE,
                             feature.presence_score,
                             decoded.presence_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, feature.impact_score, decoded.impact_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE,
                             feature.baseline_distance,
                             decoded.baseline_distance);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE,
                             feature.phase_acceleration_peak,
                             decoded.phase_acceleration_peak);
}

static void test_encoding_uses_little_endian_fields_and_trailing_crc(void)
{
    sensing_feature_t feature = {0};
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    const size_t crc_offset = offsetof(feature_packet_v1_t, crc16);

    feature.sequence = UINT32_C(0x1234);
    feature.timestamp_ms = UINT32_C(0x89abcdef);
    feature.health_flags = UINT16_C(0xa55a);

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_VERSION,
                          packet[offsetof(feature_packet_v1_t, version)]);
    TEST_ASSERT_EQUAL_INT(2, packet[offsetof(feature_packet_v1_t, node_id)]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0x34), packet[offsetof(feature_packet_v1_t, sequence)]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0x12), packet[offsetof(feature_packet_v1_t, sequence) + 1]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0xef), packet[offsetof(feature_packet_v1_t, timestamp_ms)]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0xcd), packet[offsetof(feature_packet_v1_t, timestamp_ms) + 1]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0xab), packet[offsetof(feature_packet_v1_t, timestamp_ms) + 2]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0x89), packet[offsetof(feature_packet_v1_t, timestamp_ms) + 3]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0x5a), packet[offsetof(feature_packet_v1_t, health_flags)]);
    TEST_ASSERT_EQUAL_INT(UINT8_C(0xa5),
                          packet[offsetof(feature_packet_v1_t, health_flags) + 1]);
    TEST_ASSERT_EQUAL_INT(feature_protocol_crc16_ccitt_false(packet, crc_offset),
                          test_read_le16(packet, crc_offset));
}

static void test_payload_corruption_returns_bad_crc(void)
{
    const sensing_feature_t feature = test_feature();
    sensing_feature_t decoded;
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    uint8_t node_id;

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    packet[offsetof(feature_packet_v1_t, impact_q15)] ^= UINT8_C(0x01);
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_BAD_CRC,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));
}

static void test_recomputed_crc_reaches_version_gate(void)
{
    const sensing_feature_t feature = test_feature();
    sensing_feature_t decoded;
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    uint8_t node_id;
    const size_t crc_offset = offsetof(feature_packet_v1_t, crc16);

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    packet[offsetof(feature_packet_v1_t, version)] = FEATURE_PROTOCOL_VERSION + 1;
    test_write_le16(packet,
                    crc_offset,
                    feature_protocol_crc16_ccitt_false(packet, crc_offset));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_BAD_VERSION,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));
}

static void test_crc16_ccitt_false_known_vector(void)
{
    static const uint8_t vector[] = "123456789";

    TEST_ASSERT_EQUAL_INT(UINT16_C(0x29b1),
                          feature_protocol_crc16_ccitt_false(vector, sizeof(vector) - 1));
}

static void test_null_and_wrong_length_parameters_are_rejected(void)
{
    const sensing_feature_t feature = test_feature();
    sensing_feature_t decoded;
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    uint8_t node_id;

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_INVALID_ARGUMENT,
                          feature_protocol_encode(2, NULL, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_INVALID_ARGUMENT,
                          feature_protocol_encode(2, &feature, NULL, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_BAD_LENGTH,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet) - 1));

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_INVALID_ARGUMENT,
                          feature_protocol_decode(NULL, sizeof(packet), &node_id, &decoded));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_INVALID_ARGUMENT,
                          feature_protocol_decode(packet, sizeof(packet), NULL, &decoded));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_INVALID_ARGUMENT,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, NULL));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_BAD_LENGTH,
                          feature_protocol_decode(packet, sizeof(packet) - 1, &node_id, &decoded));
    TEST_ASSERT_EQUAL_INT(UINT16_C(0xffff),
                          feature_protocol_crc16_ccitt_false(NULL, 0));
    TEST_ASSERT_EQUAL_INT(0, feature_protocol_crc16_ccitt_false(NULL, 1));
}

static void test_quantization_saturates_and_nonfinite_values_encode_as_zero(void)
{
    sensing_feature_t feature = {0};
    sensing_feature_t decoded;
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];
    uint8_t node_id;

    feature.quality_score = 2.0f;
    feature.packet_rate = 1000000.0f;
    feature.loss_rate = -1.0f;
    feature.rssi_delta = 1000000.0f;
    feature.motion_score = NAN;
    feature.presence_score = INFINITY;
    feature.impact_score = -INFINITY;
    feature.baseline_distance = -1000000.0f;
    feature.phase_acceleration_peak = 1000000.0f;

    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, 1.0f, decoded.quality_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 65535.0f / 256.0f, decoded.packet_rate);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, 0.0f, decoded.loss_rate);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 32767.0f / 256.0f, decoded.rssi_delta);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, 0.0f, decoded.motion_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, 0.0f, decoded.presence_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q15_TOLERANCE, 0.0f, decoded.impact_score);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 0.0f, decoded.baseline_distance);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE,
                             65535.0f / 256.0f,
                             decoded.phase_acceleration_peak);

    feature.rssi_delta = -1000000.0f;
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, -128.0f, decoded.rssi_delta);

    feature.packet_rate = NAN;
    feature.rssi_delta = INFINITY;
    feature.baseline_distance = INFINITY;
    feature.phase_acceleration_peak = -INFINITY;
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_encode(2, &feature, packet, sizeof(packet)));
    TEST_ASSERT_EQUAL_INT(FEATURE_PROTOCOL_OK,
                          feature_protocol_decode(packet, sizeof(packet), &node_id, &decoded));
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 0.0f, decoded.packet_rate);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 0.0f, decoded.rssi_delta);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 0.0f, decoded.baseline_distance);
    TEST_ASSERT_FLOAT_WITHIN(TEST_Q8_8_TOLERANCE, 0.0f, decoded.phase_acceleration_peak);

    TEST_ASSERT_TRUE(isfinite(decoded.quality_score));
    TEST_ASSERT_TRUE(isfinite(decoded.packet_rate));
    TEST_ASSERT_TRUE(isfinite(decoded.loss_rate));
    TEST_ASSERT_TRUE(isfinite(decoded.rssi_delta));
    TEST_ASSERT_TRUE(isfinite(decoded.motion_score));
    TEST_ASSERT_TRUE(isfinite(decoded.presence_score));
    TEST_ASSERT_TRUE(isfinite(decoded.impact_score));
    TEST_ASSERT_TRUE(isfinite(decoded.baseline_distance));
    TEST_ASSERT_TRUE(isfinite(decoded.phase_acceleration_peak));
}

int main(void)
{
    test_round_trip_preserves_feature_within_quantization_tolerance();
    test_encoding_uses_little_endian_fields_and_trailing_crc();
    test_payload_corruption_returns_bad_crc();
    test_recomputed_crc_reaches_version_gate();
    test_crc16_ccitt_false_known_vector();
    test_null_and_wrong_length_parameters_are_rejected();
    test_quantization_saturates_and_nonfinite_values_encode_as_zero();

    return test_finish();
}

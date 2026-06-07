#include "sensing_core.h"
#include "test_common.h"

#include <stdint.h>

static sensing_csi_frame_t sensing_test_frame(void)
{
    sensing_csi_frame_t frame = {0};

    frame.rssi = -50;
    frame.csi_len = 24;
    return frame;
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

    return test_finish();
}

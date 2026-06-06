#include "sensing_core.h"

#include <math.h>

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

#ifndef FALL_DETECTOR_H
#define FALL_DETECTOR_H

#include <stdbool.h>
#include <stdint.h>

#define FALL_IMPACT_CONFIRM_BUCKETS 2U
#define FALL_IMPACT_CONFIRM_WINDOW_MS UINT32_C(500)
#define FALL_RECOVERY_MOTION_THRESHOLD 0.30f
#define FALL_STILL_MOTION_THRESHOLD 0.20f
#define FALL_PRESENCE_THRESHOLD 0.50f
#define FALL_STILLNESS_REQUIRED_MS UINT32_C(10000)

typedef enum {
    FALL_STATE_NORMAL = 0,
    FALL_STATE_IMPACT_CANDIDATE,
    FALL_STATE_POST_IMPACT_VERIFY,
    FALL_STATE_FALL_SUSPECTED
} fall_state_t;

typedef struct {
    float motion;
    float presence;
    uint8_t impact_nodes;
    uint8_t active_nodes;
    bool degraded;
} fall_observation_t;

typedef struct {
    fall_state_t state;
    uint32_t candidate_started_ms;
    uint32_t stillness_started_ms;
    uint8_t impact_confirm_buckets;
    bool stillness_active;
} fall_detector_t;

void fall_detector_init(fall_detector_t *detector);
fall_state_t fall_detector_update(fall_detector_t *detector,
                                  const fall_observation_t *observation,
                                  uint32_t now_ms);
void fall_detector_reset(fall_detector_t *detector);
fall_state_t fall_detector_state(const fall_detector_t *detector);

#endif

#include "fall_detector.h"

#include <math.h>
#include <string.h>

static float fall_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    if (value >= 1.0f) {
        return 1.0f;
    }
    return value;
}

void fall_detector_init(fall_detector_t *detector)
{
    if (detector != NULL) {
        memset(detector, 0, sizeof(*detector));
        detector->state = FALL_STATE_NORMAL;
    }
}

void fall_detector_reset(fall_detector_t *detector)
{
    fall_detector_init(detector);
}

fall_state_t fall_detector_state(const fall_detector_t *detector)
{
    return detector == NULL ? FALL_STATE_NORMAL : detector->state;
}

static void fall_detector_begin_candidate(fall_detector_t *detector, uint32_t now_ms)
{
    detector->state = FALL_STATE_IMPACT_CANDIDATE;
    detector->candidate_started_ms = now_ms;
    detector->impact_confirm_buckets = 1U;
    detector->stillness_active = false;
}

static void fall_detector_begin_verification(fall_detector_t *detector,
                                             const fall_observation_t *observation,
                                             uint32_t now_ms)
{
    detector->state = FALL_STATE_POST_IMPACT_VERIFY;
    detector->stillness_active =
        fall_clamp_score(observation->motion) < FALL_STILL_MOTION_THRESHOLD &&
        fall_clamp_score(observation->presence) >= FALL_PRESENCE_THRESHOLD;
    detector->stillness_started_ms = now_ms;
}

fall_state_t fall_detector_update(fall_detector_t *detector,
                                  const fall_observation_t *observation,
                                  uint32_t now_ms)
{
    if (detector == NULL || observation == NULL) {
        return FALL_STATE_NORMAL;
    }

    const float motion = fall_clamp_score(observation->motion);
    const float presence = fall_clamp_score(observation->presence);
    const bool enough_nodes = observation->active_nodes >= 2U;
    const bool impact_consensus = enough_nodes && observation->impact_nodes >= 2U;

    if (!enough_nodes) {
        fall_detector_reset(detector);
        return detector->state;
    }

    switch (detector->state) {
    case FALL_STATE_NORMAL:
        if (impact_consensus) {
            fall_detector_begin_candidate(detector, now_ms);
        }
        break;

    case FALL_STATE_IMPACT_CANDIDATE:
        if (now_ms - detector->candidate_started_ms > FALL_IMPACT_CONFIRM_WINDOW_MS) {
            fall_detector_reset(detector);
            if (impact_consensus) {
                fall_detector_begin_candidate(detector, now_ms);
            }
        } else if (impact_consensus) {
            detector->impact_confirm_buckets++;
            if (detector->impact_confirm_buckets >= FALL_IMPACT_CONFIRM_BUCKETS) {
                fall_detector_begin_verification(detector, observation, now_ms);
            }
        }
        break;

    case FALL_STATE_POST_IMPACT_VERIFY:
        if (motion >= FALL_RECOVERY_MOTION_THRESHOLD ||
            presence < FALL_PRESENCE_THRESHOLD) {
            fall_detector_reset(detector);
            break;
        }
        if (motion >= FALL_STILL_MOTION_THRESHOLD) {
            detector->stillness_active = false;
            break;
        }
        if (!detector->stillness_active) {
            detector->stillness_active = true;
            detector->stillness_started_ms = now_ms;
        } else if (now_ms - detector->stillness_started_ms >= FALL_STILLNESS_REQUIRED_MS) {
            detector->state = FALL_STATE_FALL_SUSPECTED;
        }
        break;

    case FALL_STATE_FALL_SUSPECTED:
        if (motion >= FALL_RECOVERY_MOTION_THRESHOLD ||
            presence < FALL_PRESENCE_THRESHOLD) {
            fall_detector_reset(detector);
        }
        break;
    }

    return detector->state;
}

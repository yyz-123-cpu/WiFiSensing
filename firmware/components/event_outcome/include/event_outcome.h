#ifndef EVENT_OUTCOME_H
#define EVENT_OUTCOME_H

#include <stdbool.h>
#include <stdint.h>

#define EVENT_OUTCOME_BASELINE_WINDOW 50U
#define EVENT_OUTCOME_BASELINE_MIN_SAMPLES 20U
#define EVENT_OUTCOME_BASELINE_HOLDOFF_MS UINT32_C(3000)
#define EVENT_OUTCOME_VERIFY_MS UINT32_C(10000)
#define EVENT_OUTCOME_MAX_SAMPLE_INTERVAL_MS UINT32_C(250)
#define EVENT_OUTCOME_ELIGIBLE_MOTION_THRESHOLD 0.30f
#define EVENT_OUTCOME_ELIGIBLE_MOTION_MS UINT32_C(1500)
#define EVENT_OUTCOME_LOW_MOTION_THRESHOLD 0.20f
#define EVENT_OUTCOME_PRESENCE_THRESHOLD 0.60f
#define EVENT_OUTCOME_PRESENCE_DELTA_THRESHOLD 0.15f
#define EVENT_OUTCOME_RECOVERY_PRESENCE_TOLERANCE 0.10f
#define EVENT_OUTCOME_REQUIRED_RATIO 0.80f

typedef enum {
    EVENT_OUTCOME_IDLE = 0,
    EVENT_OUTCOME_VERIFYING
} event_outcome_state_t;

typedef enum {
    EVENT_OUTCOME_VERDICT_NONE = 0,
    EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME,
    EVENT_OUTCOME_VERDICT_RECOVERED_OR_UNCHANGED,
    EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE
} event_outcome_verdict_t;

typedef enum {
    EVENT_OUTCOME_REASON_NONE = 0,
    EVENT_OUTCOME_REASON_COLLECTING,
    EVENT_OUTCOME_REASON_PERSISTENT_CHANGE_AND_STILLNESS,
    EVENT_OUTCOME_REASON_NO_PERSISTENT_CHANGE,
    EVENT_OUTCOME_REASON_POOR_NODE_HEALTH,
    EVENT_OUTCOME_REASON_BASELINE_NOT_READY
} event_outcome_reason_t;

typedef struct {
    float motion;
    float presence;
    uint8_t active_nodes;
} event_outcome_observation_t;

typedef struct {
    uint32_t episode_id;
    uint32_t duration_ms;
    uint32_t baseline_samples;
    float baseline_presence;
    float post_presence_avg;
    float presence_delta;
    float low_motion_ratio;
    float healthy_ratio;
    event_outcome_verdict_t verdict;
    event_outcome_reason_t reason;
} event_outcome_summary_t;

typedef struct {
    event_outcome_state_t state;
    float baseline_window[EVENT_OUTCOME_BASELINE_WINDOW];
    float baseline_sum;
    uint32_t baseline_samples;
    uint32_t baseline_index;
    uint32_t last_disturbance_ms;
    uint32_t active_episode_id;
    uint32_t started_ms;
    uint32_t last_update_ms;
    uint32_t frozen_baseline_samples;
    uint32_t post_presence_samples;
    uint32_t low_motion_ms;
    uint32_t healthy_ms;
    bool baseline_locked;
    bool recovery_motion_seen;
    float frozen_baseline_presence;
    float post_presence_sum;
    event_outcome_summary_t latest;
} event_outcome_verifier_t;

void event_outcome_init(event_outcome_verifier_t *verifier);
void event_outcome_note_disturbance(event_outcome_verifier_t *verifier,
                                    uint32_t now_ms);
bool event_outcome_begin(event_outcome_verifier_t *verifier,
                         uint32_t episode_id,
                         float motion_peak,
                         uint32_t motion_duration_ms,
                         uint8_t impact_nodes_peak,
                         uint32_t now_ms);
bool event_outcome_update(event_outcome_verifier_t *verifier,
                          const event_outcome_observation_t *observation,
                          uint32_t now_ms,
                          event_outcome_summary_t *completed);
event_outcome_state_t event_outcome_state(
    const event_outcome_verifier_t *verifier);
uint32_t event_outcome_active_episode_id(
    const event_outcome_verifier_t *verifier);
uint32_t event_outcome_baseline_samples(
    const event_outcome_verifier_t *verifier);
float event_outcome_baseline_presence(
    const event_outcome_verifier_t *verifier);
const event_outcome_summary_t *event_outcome_latest(
    const event_outcome_verifier_t *verifier);
const char *event_outcome_state_name(event_outcome_state_t state);
const char *event_outcome_verdict_name(event_outcome_verdict_t verdict);
const char *event_outcome_reason_name(event_outcome_reason_t reason);

#endif

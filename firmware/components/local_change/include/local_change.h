#ifndef LOCAL_CHANGE_H
#define LOCAL_CHANGE_H

#include <stdbool.h>
#include <stdint.h>

#define LOCAL_CHANGE_NODE_COUNT 3U
#define LOCAL_CHANGE_BASELINE_WINDOW 50U
#define LOCAL_CHANGE_BASELINE_MIN_SAMPLES 20U
#define LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS UINT32_C(500)
#define LOCAL_CHANGE_VERIFY_MS UINT32_C(10000)
#define LOCAL_CHANGE_RECOVERY_MS UINT32_C(3000)
#define LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS UINT32_C(250)
#define LOCAL_CHANGE_LOW_MOTION_THRESHOLD 0.20f
#define LOCAL_CHANGE_PRESENCE_THRESHOLD 0.60f
#define LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD 0.30f
#define LOCAL_CHANGE_RECOVERY_DELTA_THRESHOLD 0.15f
#define LOCAL_CHANGE_BASELINE_MAX_PRESENCE 0.45f
#define LOCAL_CHANGE_BASELINE_FREEZE_DELTA 0.10f
#define LOCAL_CHANGE_REQUIRED_RATIO 0.80f
#define LOCAL_CHANGE_STRONG_DELTA_THRESHOLD 0.38f
#define LOCAL_CHANGE_STRONG_REQUIRED_RATIO 0.45f
#define LOCAL_CHANGE_SCENE_OCCUPIED_THRESHOLD 0.55f
#define LOCAL_CHANGE_RECENT_SCENE_OCCUPIED_THRESHOLD 0.50f
#define LOCAL_CHANGE_SCENE_OCCUPIED_STABLE_MS UINT32_C(1000)
#define LOCAL_CHANGE_SCENE_EMPTY_CLEAR_MS UINT32_C(3000)
#define LOCAL_CHANGE_OBJECT_TOPPLE_RISE_DELTA_THRESHOLD 0.35f
#define LOCAL_CHANGE_OBJECT_TOPPLE_DELTA_THRESHOLD 0.60f

typedef enum {
    LOCAL_CHANGE_IDLE = 0,
    LOCAL_CHANGE_VERIFYING,
    LOCAL_CHANGE_CONFIRMED_HOLD,
    LOCAL_CHANGE_RECOVERY_DEBOUNCE
} local_change_state_t;

typedef enum {
    LOCAL_CHANGE_VERDICT_NONE = 0,
    LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE,
    LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
    LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE
} local_change_verdict_t;

typedef enum {
    LOCAL_CHANGE_REASON_NONE = 0,
    LOCAL_CHANGE_REASON_COLLECTING,
    LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS,
    LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
    LOCAL_CHANGE_REASON_POOR_NODE_HEALTH,
    LOCAL_CHANGE_REASON_BASELINE_NOT_READY
} local_change_reason_t;

typedef enum {
    LOCAL_CHANGE_EVENT_NONE = 0,
    LOCAL_CHANGE_EVENT_START,
    LOCAL_CHANGE_EVENT_END
} local_change_event_type_t;

typedef struct {
    float motion;
    float node_presence[LOCAL_CHANGE_NODE_COUNT];
    bool node_active[LOCAL_CHANGE_NODE_COUNT];
    bool impact_context;
} local_change_observation_t;

typedef struct {
    uint32_t id;
    uint32_t duration_ms;
    uint32_t baseline_samples;
    uint8_t node;
    float baseline_presence;
    float post_presence_avg;
    float presence_delta;
    float persistent_ratio;
    float low_motion_ratio;
    float healthy_ratio;
    bool impact_context;
    bool scene_occupied_before;
    local_change_verdict_t verdict;
    local_change_reason_t reason;
} local_change_summary_t;

typedef struct {
    local_change_event_type_t type;
    local_change_summary_t summary;
} local_change_event_t;

typedef struct {
    local_change_state_t state;
    float baseline_window[LOCAL_CHANGE_NODE_COUNT][LOCAL_CHANGE_BASELINE_WINDOW];
    float baseline_sum[LOCAL_CHANGE_NODE_COUNT];
    uint32_t baseline_samples[LOCAL_CHANGE_NODE_COUNT];
    uint32_t baseline_index[LOCAL_CHANGE_NODE_COUNT];
    uint32_t next_id;
    uint32_t active_id;
    uint32_t started_ms;
    uint32_t last_update_ms;
    uint32_t candidate_last_update_ms;
    uint32_t candidate_elapsed_ms;
    uint32_t frozen_baseline_samples;
    uint32_t post_presence_samples;
    uint32_t persistent_ms;
    uint32_t low_motion_ms;
    uint32_t healthy_ms;
    uint32_t recovery_started_ms;
    uint32_t recovery_healthy_ms;
    uint32_t recovery_low_motion_ms;
    uint32_t recovery_samples;
    uint32_t scene_latch_last_update_ms;
    uint32_t scene_occupied_stable_ms;
    uint32_t scene_empty_stable_ms;
    uint8_t candidate_node;
    uint8_t active_node;
    bool candidate_impact_context;
    bool active_impact_context;
    bool active_scene_occupied_before;
    bool scene_latch_has_update;
    bool stable_scene_occupied;
    int8_t candidate_direction;
    int8_t active_direction;
    float frozen_baseline_presence;
    float post_presence_sum;
    float recovery_presence_sum;
    local_change_summary_t latest;
} local_change_verifier_t;

void local_change_init(local_change_verifier_t *verifier);
bool local_change_update(local_change_verifier_t *verifier,
                         const local_change_observation_t *observation,
                         uint32_t now_ms,
                         local_change_event_t *event);
local_change_state_t local_change_state(
    const local_change_verifier_t *verifier);
uint32_t local_change_active_id(const local_change_verifier_t *verifier);
uint8_t local_change_active_node(const local_change_verifier_t *verifier);
const local_change_summary_t *local_change_latest(
    const local_change_verifier_t *verifier);
bool local_change_summary_is_object_topple_candidate(
    const local_change_summary_t *summary);
const char *local_change_state_name(local_change_state_t state);
const char *local_change_verdict_name(local_change_verdict_t verdict);
const char *local_change_reason_name(local_change_reason_t reason);

#endif

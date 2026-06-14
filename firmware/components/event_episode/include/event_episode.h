#ifndef EVENT_EPISODE_H
#define EVENT_EPISODE_H

#include <stdbool.h>
#include <stdint.h>

#define EVENT_EPISODE_NODE_COUNT 3U
#define EVENT_EPISODE_MOTION_THRESHOLD 0.20f
#define EVENT_EPISODE_IMPACT_THRESHOLD 0.40f
#define EVENT_EPISODE_MAX_SAMPLE_INTERVAL_MS UINT32_C(250)
#define EVENT_EPISODE_QUIET_MS UINT32_C(700)
#define EVENT_EPISODE_MAX_DURATION_MS UINT32_C(5000)
#define EVENT_EPISODE_PEAK_ORDER_MS INT32_C(300)
#define EVENT_EPISODE_IMPACT_RATIO_THRESHOLD 0.55f

typedef enum {
    EVENT_EPISODE_IDLE = 0,
    EVENT_EPISODE_ACTIVE
} event_episode_state_t;

typedef enum {
    EVENT_EPISODE_VERDICT_NONE = 0,
    EVENT_EPISODE_VERDICT_UNKNOWN,
    EVENT_EPISODE_VERDICT_SUSTAINED_MOTION,
    EVENT_EPISODE_VERDICT_IMPACT_LIKE
} event_episode_verdict_t;

typedef enum {
    EVENT_EPISODE_REASON_NONE = 0,
    EVENT_EPISODE_REASON_COLLECTING,
    EVENT_EPISODE_REASON_NO_IMPACT_CONSENSUS,
    EVENT_EPISODE_REASON_MOTION_PEAK_BEFORE_IMPACT,
    EVENT_EPISODE_REASON_IMPACT_PRECEDES_MOTION,
    EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE
} event_episode_reason_t;

typedef enum {
    EVENT_EPISODE_CLOSE_NONE = 0,
    EVENT_EPISODE_CLOSE_QUIET,
    EVENT_EPISODE_CLOSE_MAX_DURATION
} event_episode_close_reason_t;

typedef struct {
    float motion;
    float impact;
    float node_motion[EVENT_EPISODE_NODE_COUNT];
    float node_impact[EVENT_EPISODE_NODE_COUNT];
    uint8_t impact_nodes;
    uint8_t active_nodes;
} event_episode_observation_t;

typedef struct {
    uint32_t id;
    uint32_t duration_ms;
    uint32_t motion_duration_ms;
    int32_t peak_delta_ms;
    float motion_peak;
    float impact_peak;
    float node_motion_peak[EVENT_EPISODE_NODE_COUNT];
    float node_impact_peak[EVENT_EPISODE_NODE_COUNT];
    float node_ratio_median;
    uint8_t max_impact_nodes;
    event_episode_verdict_t verdict;
    event_episode_reason_t reason;
    event_episode_close_reason_t close_reason;
} event_episode_summary_t;

typedef struct {
    event_episode_state_t state;
    uint32_t next_id;
    uint32_t active_id;
    uint32_t started_ms;
    uint32_t last_active_ms;
    uint32_t last_update_ms;
    uint32_t motion_peak_ms;
    uint32_t impact_peak_ms;
    uint32_t motion_run_ms;
    uint32_t motion_duration_ms;
    float motion_peak;
    float impact_peak;
    float node_motion_peak[EVENT_EPISODE_NODE_COUNT];
    float node_impact_peak[EVENT_EPISODE_NODE_COUNT];
    uint8_t max_impact_nodes;
    bool motion_evidence_seen;
    bool impact_evidence_seen;
    event_episode_summary_t latest;
} event_episode_tracker_t;

void event_episode_init(event_episode_tracker_t *tracker);
bool event_episode_update(event_episode_tracker_t *tracker,
                          const event_episode_observation_t *observation,
                          uint32_t now_ms,
                          event_episode_summary_t *completed);
event_episode_state_t event_episode_state(const event_episode_tracker_t *tracker);
uint32_t event_episode_active_id(const event_episode_tracker_t *tracker);
const event_episode_summary_t *event_episode_latest(
    const event_episode_tracker_t *tracker);
const char *event_episode_state_name(event_episode_state_t state);
const char *event_episode_verdict_name(event_episode_verdict_t verdict);
const char *event_episode_reason_name(event_episode_reason_t reason);
const char *event_episode_close_reason_name(event_episode_close_reason_t reason);

#endif

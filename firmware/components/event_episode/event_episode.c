#include "event_episode.h"

#include <math.h>
#include <string.h>

static float event_episode_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    if (value >= 1.0f) {
        return 1.0f;
    }
    return value;
}

static bool event_episode_has_evidence(const event_episode_observation_t *observation)
{
    return event_episode_clamp_score(observation->motion) >=
               EVENT_EPISODE_MOTION_THRESHOLD ||
           (observation->active_nodes >= 2U && observation->impact_nodes >= 2U);
}

static void event_episode_clear_active(event_episode_tracker_t *tracker)
{
    const uint32_t next_id = tracker->next_id;
    const event_episode_summary_t latest = tracker->latest;

    memset(tracker, 0, sizeof(*tracker));
    tracker->next_id = next_id;
    tracker->latest = latest;
}

void event_episode_init(event_episode_tracker_t *tracker)
{
    if (tracker != NULL) {
        memset(tracker, 0, sizeof(*tracker));
        tracker->next_id = 1U;
    }
}

event_episode_state_t event_episode_state(const event_episode_tracker_t *tracker)
{
    return tracker == NULL ? EVENT_EPISODE_IDLE : tracker->state;
}

uint32_t event_episode_active_id(const event_episode_tracker_t *tracker)
{
    return tracker == NULL ? 0U : tracker->active_id;
}

const event_episode_summary_t *event_episode_latest(
    const event_episode_tracker_t *tracker)
{
    static const event_episode_summary_t empty;

    return tracker == NULL ? &empty : &tracker->latest;
}

static void event_episode_begin(event_episode_tracker_t *tracker, uint32_t now_ms)
{
    tracker->state = EVENT_EPISODE_ACTIVE;
    tracker->active_id = tracker->next_id++;
    tracker->started_ms = now_ms;
    tracker->last_active_ms = now_ms;
    tracker->last_update_ms = now_ms;
}

static void event_episode_record(event_episode_tracker_t *tracker,
                                 const event_episode_observation_t *observation,
                                 uint32_t now_ms)
{
    const float motion = event_episode_clamp_score(observation->motion);
    const float impact = event_episode_clamp_score(observation->impact);
    const uint32_t elapsed_ms = now_ms - tracker->last_update_ms;

    if (motion >= EVENT_EPISODE_MOTION_THRESHOLD) {
        tracker->motion_evidence_seen = true;
        tracker->motion_run_ms += elapsed_ms;
        if (tracker->motion_run_ms > tracker->motion_duration_ms) {
            tracker->motion_duration_ms = tracker->motion_run_ms;
        }
        if (motion > tracker->motion_peak) {
            tracker->motion_peak = motion;
            tracker->motion_peak_ms = now_ms;
        }
    } else {
        tracker->motion_run_ms = 0U;
    }
    const bool impact_consensus =
        observation->active_nodes >= 2U && observation->impact_nodes >= 2U;
    if (impact_consensus) {
        tracker->impact_evidence_seen = true;
        if (impact > tracker->impact_peak) {
            tracker->impact_peak = impact;
            tracker->impact_peak_ms = now_ms;
        }
    }
    if (observation->impact_nodes > tracker->max_impact_nodes) {
        tracker->max_impact_nodes = observation->impact_nodes;
    }

    for (size_t index = 0; index < EVENT_EPISODE_NODE_COUNT; index++) {
        const float node_motion =
            event_episode_clamp_score(observation->node_motion[index]);
        const float node_impact =
            event_episode_clamp_score(observation->node_impact[index]);
        if (node_motion > tracker->node_motion_peak[index]) {
            tracker->node_motion_peak[index] = node_motion;
        }
        if (node_impact > tracker->node_impact_peak[index]) {
            tracker->node_impact_peak[index] = node_impact;
        }
    }

    if (event_episode_has_evidence(observation)) {
        tracker->last_active_ms = now_ms;
    }
    tracker->last_update_ms = now_ms;
}

static float event_episode_ratio_median(const event_episode_tracker_t *tracker)
{
    float ratios[EVENT_EPISODE_NODE_COUNT];
    size_t count = 0U;

    for (size_t index = 0; index < EVENT_EPISODE_NODE_COUNT; index++) {
        if (tracker->node_impact_peak[index] > 0.0f) {
            ratios[count++] =
                tracker->node_motion_peak[index] / tracker->node_impact_peak[index];
        }
    }
    if (count == 0U) {
        return 0.0f;
    }

    for (size_t index = 1U; index < count; index++) {
        const float value = ratios[index];
        size_t position = index;
        while (position > 0U && ratios[position - 1U] > value) {
            ratios[position] = ratios[position - 1U];
            position--;
        }
        ratios[position] = value;
    }

    if ((count & 1U) != 0U) {
        return ratios[count / 2U];
    }
    return (ratios[count / 2U - 1U] + ratios[count / 2U]) * 0.5f;
}

static void event_episode_complete(event_episode_tracker_t *tracker,
                                   uint32_t now_ms,
                                   event_episode_close_reason_t close_reason,
                                   event_episode_summary_t *completed)
{
    event_episode_summary_t summary = {
        .id = tracker->active_id,
        .duration_ms = now_ms - tracker->started_ms,
        .motion_duration_ms = tracker->motion_duration_ms,
        .peak_delta_ms =
            tracker->motion_evidence_seen && tracker->impact_evidence_seen
                ? (int32_t)(tracker->motion_peak_ms - tracker->impact_peak_ms)
                : 0,
        .motion_peak = tracker->motion_peak,
        .impact_peak = tracker->impact_peak,
        .node_ratio_median = event_episode_ratio_median(tracker),
        .max_impact_nodes = tracker->max_impact_nodes,
        .verdict = EVENT_EPISODE_VERDICT_UNKNOWN,
        .reason = EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE,
        .close_reason = close_reason,
    };

    memcpy(summary.node_motion_peak,
           tracker->node_motion_peak,
           sizeof(summary.node_motion_peak));
    memcpy(summary.node_impact_peak,
           tracker->node_impact_peak,
           sizeof(summary.node_impact_peak));

    if (summary.max_impact_nodes < 2U) {
        summary.reason = EVENT_EPISODE_REASON_NO_IMPACT_CONSENSUS;
    } else if (tracker->motion_evidence_seen && tracker->impact_evidence_seen &&
               summary.peak_delta_ms <= -EVENT_EPISODE_PEAK_ORDER_MS) {
        summary.verdict = EVENT_EPISODE_VERDICT_SUSTAINED_MOTION;
        summary.reason = EVENT_EPISODE_REASON_MOTION_PEAK_BEFORE_IMPACT;
    } else if (tracker->motion_evidence_seen && tracker->impact_evidence_seen &&
               summary.peak_delta_ms >= 0 &&
               summary.node_ratio_median >=
                   EVENT_EPISODE_IMPACT_RATIO_THRESHOLD) {
        summary.verdict = EVENT_EPISODE_VERDICT_IMPACT_LIKE;
        summary.reason = EVENT_EPISODE_REASON_IMPACT_PRECEDES_MOTION;
    }

    tracker->latest = summary;
    *completed = summary;
    event_episode_clear_active(tracker);
}

bool event_episode_update(event_episode_tracker_t *tracker,
                          const event_episode_observation_t *observation,
                          uint32_t now_ms,
                          event_episode_summary_t *completed)
{
    if (tracker == NULL || observation == NULL || completed == NULL) {
        return false;
    }

    if (tracker->state == EVENT_EPISODE_IDLE) {
        if (!event_episode_has_evidence(observation)) {
            return false;
        }
        event_episode_begin(tracker, now_ms);
    }

    event_episode_record(tracker, observation, now_ms);
    const bool quiet_complete =
        !event_episode_has_evidence(observation) &&
        now_ms - tracker->last_active_ms >= EVENT_EPISODE_QUIET_MS;
    const bool duration_complete =
        now_ms - tracker->started_ms >= EVENT_EPISODE_MAX_DURATION_MS;
    if (!quiet_complete && !duration_complete) {
        return false;
    }

    event_episode_complete(tracker,
                           now_ms,
                           duration_complete ? EVENT_EPISODE_CLOSE_MAX_DURATION
                                             : EVENT_EPISODE_CLOSE_QUIET,
                           completed);
    return true;
}

const char *event_episode_state_name(event_episode_state_t state)
{
    return state == EVENT_EPISODE_ACTIVE ? "ACTIVE" : "IDLE";
}

const char *event_episode_verdict_name(event_episode_verdict_t verdict)
{
    switch (verdict) {
    case EVENT_EPISODE_VERDICT_UNKNOWN:
        return "UNKNOWN";
    case EVENT_EPISODE_VERDICT_SUSTAINED_MOTION:
        return "SUSTAINED_MOTION";
    case EVENT_EPISODE_VERDICT_IMPACT_LIKE:
        return "IMPACT_LIKE";
    case EVENT_EPISODE_VERDICT_NONE:
        break;
    }
    return "NONE";
}

const char *event_episode_reason_name(event_episode_reason_t reason)
{
    switch (reason) {
    case EVENT_EPISODE_REASON_COLLECTING:
        return "COLLECTING";
    case EVENT_EPISODE_REASON_NO_IMPACT_CONSENSUS:
        return "NO_IMPACT_CONSENSUS";
    case EVENT_EPISODE_REASON_MOTION_PEAK_BEFORE_IMPACT:
        return "MOTION_PEAK_BEFORE_IMPACT";
    case EVENT_EPISODE_REASON_IMPACT_PRECEDES_MOTION:
        return "IMPACT_PRECEDES_MOTION";
    case EVENT_EPISODE_REASON_AMBIGUOUS_SHAPE:
        return "AMBIGUOUS_SHAPE";
    case EVENT_EPISODE_REASON_NONE:
        break;
    }
    return "NONE";
}

const char *event_episode_close_reason_name(event_episode_close_reason_t reason)
{
    switch (reason) {
    case EVENT_EPISODE_CLOSE_QUIET:
        return "QUIET";
    case EVENT_EPISODE_CLOSE_MAX_DURATION:
        return "MAX_DURATION";
    case EVENT_EPISODE_CLOSE_NONE:
        break;
    }
    return "NONE";
}

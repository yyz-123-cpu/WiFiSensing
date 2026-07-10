#include "local_change.h"

#include <math.h>
#include <string.h>

static float local_change_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    if (value >= 1.0f) {
        return 1.0f;
    }
    return value;
}

static float local_change_baseline_presence(
    const local_change_verifier_t *verifier,
    size_t index)
{
    if (verifier->baseline_samples[index] == 0U) {
        return 0.0f;
    }
    return verifier->baseline_sum[index] /
           (float)verifier->baseline_samples[index];
}

static void local_change_push_baseline(local_change_verifier_t *verifier,
                                       size_t index,
                                       float presence)
{
    if (verifier->baseline_samples[index] == LOCAL_CHANGE_BASELINE_WINDOW) {
        verifier->baseline_sum[index] -=
            verifier->baseline_window[index][verifier->baseline_index[index]];
    } else {
        verifier->baseline_samples[index]++;
    }

    verifier->baseline_window[index][verifier->baseline_index[index]] =
        presence;
    verifier->baseline_sum[index] += presence;
    verifier->baseline_index[index] =
        (verifier->baseline_index[index] + 1U) % LOCAL_CHANGE_BASELINE_WINDOW;
}

static void local_change_reset_baseline(local_change_verifier_t *verifier,
                                        size_t index,
                                        float presence)
{
    const float value = local_change_clamp_score(presence);

    for (size_t sample = 0U; sample < LOCAL_CHANGE_BASELINE_WINDOW; sample++) {
        verifier->baseline_window[index][sample] = value;
    }
    verifier->baseline_sum[index] =
        value * (float)LOCAL_CHANGE_BASELINE_WINDOW;
    verifier->baseline_samples[index] = LOCAL_CHANGE_BASELINE_WINDOW;
    verifier->baseline_index[index] = 0U;
}

static void local_change_rebase_static_scene(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation)
{
    if (local_change_clamp_score(observation->motion) >=
        LOCAL_CHANGE_LOW_MOTION_THRESHOLD) {
        return;
    }

    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        if (!observation->node_active[index]) {
            continue;
        }
        local_change_reset_baseline(
            verifier,
            index,
            observation->node_presence[index]);
    }
}

static bool local_change_scene_occupied_before(
    const local_change_verifier_t *verifier)
{
    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        if (verifier->baseline_samples[index] <
            LOCAL_CHANGE_BASELINE_MIN_SAMPLES) {
            continue;
        }
        if (local_change_baseline_presence(verifier, index) >=
            LOCAL_CHANGE_SCENE_OCCUPIED_THRESHOLD) {
            return true;
        }
    }
    return false;
}

static bool local_change_observation_has_static_occupancy(
    const local_change_observation_t *observation)
{
    if (local_change_clamp_score(observation->motion) >=
        LOCAL_CHANGE_LOW_MOTION_THRESHOLD) {
        return false;
    }

    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        if (observation->node_active[index] &&
            local_change_clamp_score(observation->node_presence[index]) >=
                LOCAL_CHANGE_RECENT_SCENE_OCCUPIED_THRESHOLD) {
            return true;
        }
    }
    return false;
}

static void local_change_update_scene_occupancy_latch(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    uint32_t now_ms)
{
    if (!verifier->scene_latch_has_update) {
        verifier->scene_latch_has_update = true;
        verifier->scene_latch_last_update_ms = now_ms;
        return;
    }

    const uint32_t elapsed_ms = now_ms - verifier->scene_latch_last_update_ms;
    verifier->scene_latch_last_update_ms = now_ms;
    if (elapsed_ms > LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS ||
        local_change_clamp_score(observation->motion) >=
            LOCAL_CHANGE_LOW_MOTION_THRESHOLD) {
        verifier->scene_occupied_stable_ms = 0U;
        verifier->scene_empty_stable_ms = 0U;
        return;
    }

    if (local_change_observation_has_static_occupancy(observation)) {
        verifier->scene_occupied_stable_ms += elapsed_ms;
        verifier->scene_empty_stable_ms = 0U;
        if (verifier->scene_occupied_stable_ms >=
            LOCAL_CHANGE_SCENE_OCCUPIED_STABLE_MS) {
            verifier->stable_scene_occupied = true;
        }
    } else {
        verifier->scene_empty_stable_ms += elapsed_ms;
        verifier->scene_occupied_stable_ms = 0U;
        if (verifier->scene_empty_stable_ms >=
            LOCAL_CHANGE_SCENE_EMPTY_CLEAR_MS) {
            verifier->stable_scene_occupied = false;
        }
    }
}

static bool local_change_node_qualifies(
    const local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    size_t index,
    float *score_out,
    int8_t *direction_out)
{
    if (!observation->node_active[index] ||
        verifier->baseline_samples[index] <
            LOCAL_CHANGE_BASELINE_MIN_SAMPLES) {
        return false;
    }

    const float presence =
        local_change_clamp_score(observation->node_presence[index]);
    const float baseline = local_change_baseline_presence(verifier, index);
    const float delta = presence - baseline;

    bool qualifies = false;
    int8_t direction = 0;
    float score = 0.0f;
    if (baseline <= LOCAL_CHANGE_BASELINE_MAX_PRESENCE &&
        presence >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
        delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD) {
        qualifies = true;
        direction = 1;
        score = delta;
    } else if (baseline >= LOCAL_CHANGE_SCENE_OCCUPIED_THRESHOLD &&
               -delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD) {
        qualifies = true;
        direction = -1;
        score = -delta;
    }

    if (!qualifies) {
        return false;
    }
    if (score_out != NULL) {
        *score_out = score;
    }
    if (direction_out != NULL) {
        *direction_out = direction;
    }
    return true;
}

static uint8_t local_change_select_candidate(
    const local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    int8_t *direction_out)
{
    uint8_t selected_node = 0U;
    float selected_score = 0.0f;
    int8_t selected_direction = 0;

    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        float score = 0.0f;
        int8_t direction = 0;
        if (!local_change_node_qualifies(
                verifier, observation, index, &score, &direction)) {
            continue;
        }

        if (selected_node == 0U || score > selected_score) {
            selected_node = (uint8_t)index + 1U;
            selected_score = score;
            selected_direction = direction;
        }
    }
    if (direction_out != NULL) {
        *direction_out = selected_direction;
    }
    return selected_node;
}

static void local_change_clear_candidate(local_change_verifier_t *verifier)
{
    verifier->candidate_node = 0U;
    verifier->candidate_last_update_ms = 0U;
    verifier->candidate_elapsed_ms = 0U;
    verifier->candidate_impact_context = false;
    verifier->candidate_direction = 0;
}

static void local_change_clear_recovery(local_change_verifier_t *verifier)
{
    verifier->recovery_started_ms = 0U;
    verifier->recovery_healthy_ms = 0U;
    verifier->recovery_low_motion_ms = 0U;
    verifier->recovery_samples = 0U;
    verifier->recovery_presence_sum = 0.0f;
}

static local_change_summary_t local_change_start_summary(
    const local_change_verifier_t *verifier)
{
    return (local_change_summary_t){
        .id = verifier->active_id,
        .baseline_samples = verifier->frozen_baseline_samples,
        .node = verifier->active_node,
        .baseline_presence = verifier->frozen_baseline_presence,
        .impact_context = verifier->active_impact_context,
        .scene_occupied_before = verifier->active_scene_occupied_before,
        .verdict = LOCAL_CHANGE_VERDICT_NONE,
        .reason = LOCAL_CHANGE_REASON_COLLECTING,
    };
}

static void local_change_begin_verification(local_change_verifier_t *verifier,
                                            uint32_t now_ms,
                                            local_change_event_t *event)
{
    const size_t index = (size_t)verifier->candidate_node - 1U;

    verifier->state = LOCAL_CHANGE_VERIFYING;
    verifier->active_id = verifier->next_id++;
    verifier->active_node = verifier->candidate_node;
    verifier->active_impact_context = verifier->candidate_impact_context;
    verifier->active_scene_occupied_before =
        local_change_scene_occupied_before(verifier) ||
        verifier->stable_scene_occupied;
    verifier->active_direction = verifier->candidate_direction;
    verifier->started_ms = now_ms;
    verifier->last_update_ms = now_ms;
    verifier->frozen_baseline_samples = verifier->baseline_samples[index];
    verifier->frozen_baseline_presence =
        local_change_baseline_presence(verifier, index);
    verifier->post_presence_samples = 0U;
    verifier->persistent_ms = 0U;
    verifier->low_motion_ms = 0U;
    verifier->healthy_ms = 0U;
    verifier->post_presence_sum = 0.0f;
    local_change_clear_candidate(verifier);

    event->type = LOCAL_CHANGE_EVENT_START;
    event->summary = local_change_start_summary(verifier);
}

static void local_change_clear_verification(local_change_verifier_t *verifier)
{
    verifier->state = LOCAL_CHANGE_IDLE;
    verifier->active_id = 0U;
    verifier->active_node = 0U;
    verifier->active_impact_context = false;
    verifier->active_scene_occupied_before = false;
    verifier->active_direction = 0;
    verifier->started_ms = 0U;
    verifier->last_update_ms = 0U;
    verifier->frozen_baseline_samples = 0U;
    verifier->post_presence_samples = 0U;
    verifier->persistent_ms = 0U;
    verifier->low_motion_ms = 0U;
    verifier->healthy_ms = 0U;
    verifier->frozen_baseline_presence = 0.0f;
    verifier->post_presence_sum = 0.0f;
    local_change_clear_recovery(verifier);
}

bool local_change_summary_is_object_topple_candidate(
    const local_change_summary_t *summary)
{
    if (summary == NULL ||
        summary->verdict != LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE ||
        !summary->impact_context ||
        !summary->scene_occupied_before ||
        summary->low_motion_ratio < LOCAL_CHANGE_REQUIRED_RATIO ||
        summary->healthy_ratio < LOCAL_CHANGE_REQUIRED_RATIO) {
        return false;
    }

    if (summary->presence_delta >=
            LOCAL_CHANGE_OBJECT_TOPPLE_RISE_DELTA_THRESHOLD &&
        summary->post_presence_avg >= LOCAL_CHANGE_PRESENCE_THRESHOLD) {
        return true;
    }

    return -summary->presence_delta >=
           LOCAL_CHANGE_OBJECT_TOPPLE_DELTA_THRESHOLD;
}

static void local_change_complete(local_change_verifier_t *verifier,
                                  const local_change_observation_t *observation,
                                  uint32_t now_ms,
                                  local_change_event_t *event)
{
    const uint32_t duration_ms = now_ms - verifier->started_ms;
    const float post_presence_avg =
        verifier->post_presence_samples == 0U
            ? 0.0f
            : verifier->post_presence_sum /
                  (float)verifier->post_presence_samples;
    local_change_summary_t summary = {
        .id = verifier->active_id,
        .duration_ms = duration_ms,
        .baseline_samples = verifier->frozen_baseline_samples,
        .node = verifier->active_node,
        .baseline_presence = verifier->frozen_baseline_presence,
        .post_presence_avg = post_presence_avg,
        .presence_delta =
            post_presence_avg - verifier->frozen_baseline_presence,
        .persistent_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->persistent_ms /
                                    (float)duration_ms,
        .low_motion_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->low_motion_ms /
                                    (float)duration_ms,
        .healthy_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->healthy_ms /
                                    (float)duration_ms,
        .impact_context = verifier->active_impact_context,
        .scene_occupied_before = verifier->active_scene_occupied_before,
        .verdict = LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
        .reason = LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
    };

    if (summary.baseline_samples < LOCAL_CHANGE_BASELINE_MIN_SAMPLES) {
        summary.verdict = LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = LOCAL_CHANGE_REASON_BASELINE_NOT_READY;
    } else if (summary.healthy_ratio < LOCAL_CHANGE_REQUIRED_RATIO) {
        summary.verdict = LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = LOCAL_CHANGE_REASON_POOR_NODE_HEALTH;
    } else {
        const float abs_delta =
            summary.presence_delta < 0.0f ? -summary.presence_delta
                                          : summary.presence_delta;
        const bool positive_change =
            verifier->active_direction >= 0 &&
            summary.post_presence_avg >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
            summary.presence_delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD;
        const bool negative_change =
            verifier->active_direction < 0 &&
            verifier->frozen_baseline_presence >=
                LOCAL_CHANGE_SCENE_OCCUPIED_THRESHOLD &&
            -summary.presence_delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD;
        if ((positive_change || negative_change) &&
            summary.low_motion_ratio >= LOCAL_CHANGE_REQUIRED_RATIO &&
            (summary.persistent_ratio >= LOCAL_CHANGE_REQUIRED_RATIO ||
             (abs_delta >= LOCAL_CHANGE_STRONG_DELTA_THRESHOLD &&
              summary.persistent_ratio >= LOCAL_CHANGE_STRONG_REQUIRED_RATIO))) {
            summary.verdict = LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE;
            summary.reason =
                LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS;
        }
    }

    verifier->latest = summary;
    event->type = LOCAL_CHANGE_EVENT_END;
    event->summary = summary;
    if (summary.verdict == LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE) {
        if (local_change_summary_is_object_topple_candidate(&summary)) {
            verifier->state = LOCAL_CHANGE_CONFIRMED_HOLD;
            verifier->last_update_ms = now_ms;
            local_change_clear_recovery(verifier);
        } else {
            local_change_rebase_static_scene(verifier, observation);
            local_change_clear_verification(verifier);
        }
    } else {
        local_change_clear_verification(verifier);
    }
}

void local_change_init(local_change_verifier_t *verifier)
{
    if (verifier != NULL) {
        memset(verifier, 0, sizeof(*verifier));
        verifier->next_id = 1U;
    }
}

local_change_state_t local_change_state(
    const local_change_verifier_t *verifier)
{
    return verifier == NULL ? LOCAL_CHANGE_IDLE : verifier->state;
}

uint32_t local_change_active_id(const local_change_verifier_t *verifier)
{
    return verifier == NULL ? 0U : verifier->active_id;
}

uint8_t local_change_active_node(const local_change_verifier_t *verifier)
{
    return verifier == NULL ? 0U : verifier->active_node;
}

const local_change_summary_t *local_change_latest(
    const local_change_verifier_t *verifier)
{
    static const local_change_summary_t empty;

    return verifier == NULL ? &empty : &verifier->latest;
}

static bool local_change_update_idle(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    uint32_t now_ms,
    local_change_event_t *event)
{
    local_change_update_scene_occupancy_latch(
        verifier, observation, now_ms);

    if (verifier->candidate_node != 0U) {
        const size_t index = (size_t)verifier->candidate_node - 1U;
        const uint32_t elapsed_ms = now_ms - verifier->candidate_last_update_ms;

        float unused_score = 0.0f;
        int8_t direction = 0;
        if (!local_change_node_qualifies(
                verifier, observation, index, &unused_score, &direction) ||
            direction != verifier->candidate_direction ||
            elapsed_ms > LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS) {
            local_change_clear_candidate(verifier);
            return false;
        }

        verifier->candidate_impact_context =
            verifier->candidate_impact_context || observation->impact_context;
        verifier->candidate_elapsed_ms += elapsed_ms;
        verifier->candidate_last_update_ms = now_ms;
        if (verifier->candidate_elapsed_ms >=
            LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS) {
            local_change_begin_verification(verifier, now_ms, event);
            return true;
        }
        return false;
    }

    int8_t candidate_direction = 0;
    const uint8_t candidate =
        local_change_select_candidate(verifier, observation, &candidate_direction);
    if (candidate != 0U) {
        verifier->candidate_node = candidate;
        verifier->candidate_last_update_ms = now_ms;
        verifier->candidate_elapsed_ms = 0U;
        verifier->candidate_impact_context = observation->impact_context;
        verifier->candidate_direction = candidate_direction;
        return false;
    }

    if (local_change_clamp_score(observation->motion) >=
        LOCAL_CHANGE_LOW_MOTION_THRESHOLD) {
        return false;
    }

    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        if (observation->node_active[index] &&
            verifier->baseline_samples[index] <
                LOCAL_CHANGE_BASELINE_WINDOW) {
            const float presence =
                local_change_clamp_score(observation->node_presence[index]);
            if (verifier->baseline_samples[index] >=
                    LOCAL_CHANGE_BASELINE_MIN_SAMPLES &&
                presence - local_change_baseline_presence(verifier, index) >=
                    LOCAL_CHANGE_BASELINE_FREEZE_DELTA) {
                continue;
            }
            local_change_push_baseline(
                verifier,
                index,
                presence);
        }
    }
    return false;
}

static bool local_change_recovery_sample_qualifies(
    const local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    size_t index,
    float *presence_out)
{
    if (!observation->node_active[index]) {
        return false;
    }

    const float presence =
        local_change_clamp_score(observation->node_presence[index]);
    if (presence_out != NULL) {
        *presence_out = presence;
    }

    return presence <= verifier->frozen_baseline_presence +
                           LOCAL_CHANGE_RECOVERY_DELTA_THRESHOLD &&
           local_change_clamp_score(observation->motion) <
               LOCAL_CHANGE_LOW_MOTION_THRESHOLD;
}

static void local_change_emit_recovery(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    uint32_t now_ms,
    local_change_event_t *event)
{
    const uint32_t duration_ms = now_ms - verifier->recovery_started_ms;
    const float post_presence_avg =
        verifier->recovery_samples == 0U
            ? 0.0f
            : verifier->recovery_presence_sum /
                  (float)verifier->recovery_samples;
    const local_change_summary_t summary = {
        .id = verifier->active_id,
        .duration_ms = duration_ms,
        .baseline_samples = verifier->frozen_baseline_samples,
        .node = verifier->active_node,
        .baseline_presence = verifier->frozen_baseline_presence,
        .post_presence_avg = post_presence_avg,
        .presence_delta =
            post_presence_avg - verifier->frozen_baseline_presence,
        .persistent_ratio = 0.0f,
        .low_motion_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->recovery_low_motion_ms /
                                    (float)duration_ms,
        .healthy_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->recovery_healthy_ms /
                                    (float)duration_ms,
        .impact_context = verifier->active_impact_context,
        .scene_occupied_before = verifier->active_scene_occupied_before,
        .verdict = LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
        .reason = LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
    };

    verifier->latest = summary;
    event->type = LOCAL_CHANGE_EVENT_END;
    event->summary = summary;
    local_change_rebase_static_scene(verifier, observation);
    local_change_clear_verification(verifier);
}

static bool local_change_update_confirmed(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    uint32_t now_ms,
    local_change_event_t *event)
{
    if (verifier->active_node == 0U ||
        verifier->active_node > LOCAL_CHANGE_NODE_COUNT) {
        local_change_clear_verification(verifier);
        return false;
    }

    const size_t index = (size_t)verifier->active_node - 1U;
    const uint32_t elapsed_ms = now_ms - verifier->last_update_ms;
    float presence = 0.0f;

    verifier->last_update_ms = now_ms;
    if (elapsed_ms > LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS ||
        !local_change_recovery_sample_qualifies(
            verifier, observation, index, &presence)) {
        verifier->state = LOCAL_CHANGE_CONFIRMED_HOLD;
        local_change_clear_recovery(verifier);
        return false;
    }

    if (verifier->state != LOCAL_CHANGE_RECOVERY_DEBOUNCE) {
        local_change_clear_recovery(verifier);
        verifier->state = LOCAL_CHANGE_RECOVERY_DEBOUNCE;
        verifier->recovery_started_ms = now_ms - elapsed_ms;
    }

    verifier->recovery_healthy_ms += elapsed_ms;
    verifier->recovery_low_motion_ms += elapsed_ms;
    verifier->recovery_presence_sum += presence;
    verifier->recovery_samples++;

    if (now_ms - verifier->recovery_started_ms < LOCAL_CHANGE_RECOVERY_MS) {
        return false;
    }

    local_change_emit_recovery(verifier, observation, now_ms, event);
    return true;
}

static bool local_change_update_verifying(
    local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    uint32_t now_ms,
    local_change_event_t *event)
{
    const size_t index = (size_t)verifier->active_node - 1U;
    const uint32_t elapsed_ms = now_ms - verifier->last_update_ms;

    verifier->active_impact_context =
        verifier->active_impact_context || observation->impact_context;
    if (observation->node_active[index] &&
        elapsed_ms <= LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS) {
        const float presence =
            local_change_clamp_score(observation->node_presence[index]);

        verifier->healthy_ms += elapsed_ms;
        verifier->post_presence_sum += presence;
        verifier->post_presence_samples++;
        if (presence >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
            verifier->active_direction >= 0 &&
            presence - verifier->frozen_baseline_presence >=
                LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD) {
            verifier->persistent_ms += elapsed_ms;
        } else if (
            verifier->active_direction < 0 &&
            verifier->frozen_baseline_presence - presence >=
                LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD) {
            verifier->persistent_ms += elapsed_ms;
        }
        if (local_change_clamp_score(observation->motion) <
            LOCAL_CHANGE_LOW_MOTION_THRESHOLD) {
            verifier->low_motion_ms += elapsed_ms;
        }
    }
    verifier->last_update_ms = now_ms;

    if (now_ms - verifier->started_ms < LOCAL_CHANGE_VERIFY_MS) {
        return false;
    }

    local_change_complete(verifier, observation, now_ms, event);
    return true;
}

bool local_change_update(local_change_verifier_t *verifier,
                         const local_change_observation_t *observation,
                         uint32_t now_ms,
                         local_change_event_t *event)
{
    if (verifier == NULL || observation == NULL || event == NULL) {
        return false;
    }

    memset(event, 0, sizeof(*event));
    if (verifier->state == LOCAL_CHANGE_VERIFYING) {
        return local_change_update_verifying(
            verifier, observation, now_ms, event);
    }
    if (verifier->state == LOCAL_CHANGE_CONFIRMED_HOLD ||
        verifier->state == LOCAL_CHANGE_RECOVERY_DEBOUNCE) {
        return local_change_update_confirmed(
            verifier, observation, now_ms, event);
    }
    return local_change_update_idle(verifier, observation, now_ms, event);
}

const char *local_change_state_name(local_change_state_t state)
{
    switch (state) {
    case LOCAL_CHANGE_VERIFYING:
        return "VERIFYING";
    case LOCAL_CHANGE_CONFIRMED_HOLD:
        return "CONFIRMED_HOLD";
    case LOCAL_CHANGE_RECOVERY_DEBOUNCE:
        return "RECOVERY_DEBOUNCE";
    case LOCAL_CHANGE_IDLE:
        break;
    }
    return "IDLE";
}

const char *local_change_verdict_name(local_change_verdict_t verdict)
{
    switch (verdict) {
    case LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE:
        return "LOCAL_PERSISTENT_CHANGE";
    case LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED:
        return "RECOVERED_OR_UNCHANGED";
    case LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE:
        return "INSUFFICIENT_EVIDENCE";
    case LOCAL_CHANGE_VERDICT_NONE:
        break;
    }
    return "NONE";
}

const char *local_change_reason_name(local_change_reason_t reason)
{
    switch (reason) {
    case LOCAL_CHANGE_REASON_COLLECTING:
        return "COLLECTING";
    case LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS:
        return "PERSISTENT_NODE_CHANGE_AND_STILLNESS";
    case LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE:
        return "NO_PERSISTENT_CHANGE";
    case LOCAL_CHANGE_REASON_POOR_NODE_HEALTH:
        return "POOR_NODE_HEALTH";
    case LOCAL_CHANGE_REASON_BASELINE_NOT_READY:
        return "BASELINE_NOT_READY";
    case LOCAL_CHANGE_REASON_NONE:
        break;
    }
    return "NONE";
}

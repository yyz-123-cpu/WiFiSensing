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

static bool local_change_node_qualifies(
    const local_change_verifier_t *verifier,
    const local_change_observation_t *observation,
    size_t index)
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
    if (baseline > LOCAL_CHANGE_BASELINE_MAX_PRESENCE) {
        return false;
    }
    return presence >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
           delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD;
}

static uint8_t local_change_select_candidate(
    const local_change_verifier_t *verifier,
    const local_change_observation_t *observation)
{
    uint8_t selected_node = 0U;
    float selected_delta = 0.0f;

    for (size_t index = 0U; index < LOCAL_CHANGE_NODE_COUNT; index++) {
        if (!local_change_node_qualifies(verifier, observation, index)) {
            continue;
        }

        const float delta =
            local_change_clamp_score(observation->node_presence[index]) -
            local_change_baseline_presence(verifier, index);
        if (selected_node == 0U || delta > selected_delta) {
            selected_node = (uint8_t)index + 1U;
            selected_delta = delta;
        }
    }
    return selected_node;
}

static void local_change_clear_candidate(local_change_verifier_t *verifier)
{
    verifier->candidate_node = 0U;
    verifier->candidate_last_update_ms = 0U;
    verifier->candidate_elapsed_ms = 0U;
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

static void local_change_complete(local_change_verifier_t *verifier,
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
        .verdict = LOCAL_CHANGE_VERDICT_RECOVERED_OR_UNCHANGED,
        .reason = LOCAL_CHANGE_REASON_NO_PERSISTENT_NODE_CHANGE,
    };

    if (summary.baseline_samples < LOCAL_CHANGE_BASELINE_MIN_SAMPLES) {
        summary.verdict = LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = LOCAL_CHANGE_REASON_BASELINE_NOT_READY;
    } else if (summary.healthy_ratio < LOCAL_CHANGE_REQUIRED_RATIO) {
        summary.verdict = LOCAL_CHANGE_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = LOCAL_CHANGE_REASON_POOR_NODE_HEALTH;
    } else if (
        summary.post_presence_avg >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
        summary.presence_delta >= LOCAL_CHANGE_PRESENCE_DELTA_THRESHOLD &&
        summary.low_motion_ratio >= LOCAL_CHANGE_REQUIRED_RATIO &&
        (summary.persistent_ratio >= LOCAL_CHANGE_REQUIRED_RATIO ||
         (summary.presence_delta >= LOCAL_CHANGE_STRONG_DELTA_THRESHOLD &&
           summary.persistent_ratio >= LOCAL_CHANGE_STRONG_REQUIRED_RATIO))) {
        summary.verdict = LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE;
        summary.reason =
            LOCAL_CHANGE_REASON_PERSISTENT_NODE_CHANGE_AND_STILLNESS;
    }

    verifier->latest = summary;
    event->type = LOCAL_CHANGE_EVENT_END;
    event->summary = summary;
    if (summary.verdict == LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE) {
        verifier->state = LOCAL_CHANGE_CONFIRMED_HOLD;
        verifier->last_update_ms = now_ms;
        local_change_clear_recovery(verifier);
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
    if (verifier->candidate_node != 0U) {
        const size_t index = (size_t)verifier->candidate_node - 1U;
        const uint32_t elapsed_ms = now_ms - verifier->candidate_last_update_ms;

        if (!local_change_node_qualifies(verifier, observation, index) ||
            elapsed_ms > LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS) {
            local_change_clear_candidate(verifier);
            return false;
        }

        verifier->candidate_elapsed_ms += elapsed_ms;
        verifier->candidate_last_update_ms = now_ms;
        if (verifier->candidate_elapsed_ms >=
            LOCAL_CHANGE_CANDIDATE_DEBOUNCE_MS) {
            local_change_begin_verification(verifier, now_ms, event);
            return true;
        }
        return false;
    }

    const uint8_t candidate =
        local_change_select_candidate(verifier, observation);
    if (candidate != 0U) {
        verifier->candidate_node = candidate;
        verifier->candidate_last_update_ms = now_ms;
        verifier->candidate_elapsed_ms = 0U;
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

    if (observation->node_active[index] &&
        elapsed_ms <= LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS) {
        const float presence =
            local_change_clamp_score(observation->node_presence[index]);

        verifier->healthy_ms += elapsed_ms;
        verifier->post_presence_sum += presence;
        verifier->post_presence_samples++;
        if (presence >= LOCAL_CHANGE_PRESENCE_THRESHOLD &&
            presence - verifier->frozen_baseline_presence >=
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

    local_change_complete(verifier, now_ms, event);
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

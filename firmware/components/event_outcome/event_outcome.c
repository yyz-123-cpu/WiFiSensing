#include "event_outcome.h"

#include <math.h>
#include <string.h>

static float event_outcome_clamp_score(float value)
{
    if (!isfinite(value) || value <= 0.0f) {
        return 0.0f;
    }
    if (value >= 1.0f) {
        return 1.0f;
    }
    return value;
}

void event_outcome_init(event_outcome_verifier_t *verifier)
{
    if (verifier != NULL) {
        memset(verifier, 0, sizeof(*verifier));
    }
}

event_outcome_state_t event_outcome_state(
    const event_outcome_verifier_t *verifier)
{
    return verifier == NULL ? EVENT_OUTCOME_IDLE : verifier->state;
}

uint32_t event_outcome_active_episode_id(
    const event_outcome_verifier_t *verifier)
{
    return verifier == NULL ? 0U : verifier->active_episode_id;
}

uint32_t event_outcome_baseline_samples(
    const event_outcome_verifier_t *verifier)
{
    return verifier == NULL ? 0U : verifier->baseline_samples;
}

float event_outcome_baseline_presence(
    const event_outcome_verifier_t *verifier)
{
    if (verifier == NULL || verifier->baseline_samples == 0U) {
        return 0.0f;
    }
    return verifier->baseline_sum / (float)verifier->baseline_samples;
}

const event_outcome_summary_t *event_outcome_latest(
    const event_outcome_verifier_t *verifier)
{
    static const event_outcome_summary_t empty;

    return verifier == NULL ? &empty : &verifier->latest;
}

void event_outcome_note_disturbance(event_outcome_verifier_t *verifier,
                                    uint32_t now_ms)
{
    if (verifier != NULL) {
        if (verifier->baseline_locked) {
            verifier->recovery_motion_seen = true;
        }
        verifier->last_disturbance_ms = now_ms;
    }
}

static void event_outcome_push_baseline(event_outcome_verifier_t *verifier,
                                        float presence)
{
    if (verifier->baseline_samples == EVENT_OUTCOME_BASELINE_WINDOW) {
        verifier->baseline_sum -=
            verifier->baseline_window[verifier->baseline_index];
    } else {
        verifier->baseline_samples++;
    }

    verifier->baseline_window[verifier->baseline_index] = presence;
    verifier->baseline_sum += presence;
    verifier->baseline_index =
        (verifier->baseline_index + 1U) % EVENT_OUTCOME_BASELINE_WINDOW;
}

bool event_outcome_begin(event_outcome_verifier_t *verifier,
                         uint32_t episode_id,
                         float motion_peak,
                         uint32_t motion_duration_ms,
                         uint8_t impact_nodes_peak,
                         uint32_t now_ms)
{
    if (verifier == NULL || verifier->state != EVENT_OUTCOME_IDLE ||
        event_outcome_clamp_score(motion_peak) <
            EVENT_OUTCOME_ELIGIBLE_MOTION_THRESHOLD ||
        motion_duration_ms < EVENT_OUTCOME_ELIGIBLE_MOTION_MS ||
        impact_nodes_peak < 2U) {
        return false;
    }

    verifier->state = EVENT_OUTCOME_VERIFYING;
    verifier->active_episode_id = episode_id;
    verifier->started_ms = now_ms;
    verifier->last_update_ms = now_ms;
    verifier->frozen_baseline_samples = verifier->baseline_samples;
    verifier->frozen_baseline_presence =
        event_outcome_baseline_presence(verifier);
    verifier->post_presence_samples = 0U;
    verifier->low_motion_ms = 0U;
    verifier->healthy_ms = 0U;
    verifier->post_presence_sum = 0.0f;
    return true;
}

static void event_outcome_clear_verification(event_outcome_verifier_t *verifier)
{
    verifier->state = EVENT_OUTCOME_IDLE;
    verifier->active_episode_id = 0U;
    verifier->started_ms = 0U;
    verifier->last_update_ms = 0U;
    verifier->frozen_baseline_samples = 0U;
    verifier->post_presence_samples = 0U;
    verifier->low_motion_ms = 0U;
    verifier->healthy_ms = 0U;
    verifier->frozen_baseline_presence = 0.0f;
    verifier->post_presence_sum = 0.0f;
}

static void event_outcome_complete(event_outcome_verifier_t *verifier,
                                   uint32_t now_ms,
                                   event_outcome_summary_t *completed)
{
    const uint32_t duration_ms = now_ms - verifier->started_ms;
    const float post_presence_avg =
        verifier->post_presence_samples == 0U
            ? 0.0f
            : verifier->post_presence_sum /
                  (float)verifier->post_presence_samples;
    event_outcome_summary_t summary = {
        .episode_id = verifier->active_episode_id,
        .duration_ms = duration_ms,
        .baseline_samples = verifier->frozen_baseline_samples,
        .baseline_presence = verifier->frozen_baseline_presence,
        .post_presence_avg = post_presence_avg,
        .presence_delta =
            post_presence_avg - verifier->frozen_baseline_presence,
        .low_motion_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->low_motion_ms /
                                    (float)duration_ms,
        .healthy_ratio =
            duration_ms == 0U ? 0.0f
                              : (float)verifier->healthy_ms /
                                    (float)duration_ms,
        .verdict = EVENT_OUTCOME_VERDICT_RECOVERED_OR_UNCHANGED,
        .reason = EVENT_OUTCOME_REASON_NO_PERSISTENT_CHANGE,
    };

    if (summary.baseline_samples < EVENT_OUTCOME_BASELINE_MIN_SAMPLES) {
        summary.verdict = EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = EVENT_OUTCOME_REASON_BASELINE_NOT_READY;
    } else if (summary.healthy_ratio < EVENT_OUTCOME_REQUIRED_RATIO) {
        summary.verdict = EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE;
        summary.reason = EVENT_OUTCOME_REASON_POOR_NODE_HEALTH;
    } else if (
        summary.post_presence_avg >= EVENT_OUTCOME_PRESENCE_THRESHOLD &&
        summary.presence_delta >= EVENT_OUTCOME_PRESENCE_DELTA_THRESHOLD &&
        summary.low_motion_ratio >= EVENT_OUTCOME_REQUIRED_RATIO) {
        summary.verdict = EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME;
        summary.reason = EVENT_OUTCOME_REASON_PERSISTENT_CHANGE_AND_STILLNESS;
    }

    verifier->latest = summary;
    *completed = summary;
    if (summary.verdict == EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME) {
        verifier->baseline_locked = true;
        verifier->recovery_motion_seen = false;
    } else {
        verifier->last_disturbance_ms = now_ms;
    }
    event_outcome_clear_verification(verifier);
}

bool event_outcome_update(event_outcome_verifier_t *verifier,
                          const event_outcome_observation_t *observation,
                          uint32_t now_ms,
                          event_outcome_summary_t *completed)
{
    if (verifier == NULL || observation == NULL || completed == NULL) {
        return false;
    }

    const float motion = event_outcome_clamp_score(observation->motion);
    const float presence = event_outcome_clamp_score(observation->presence);
    const bool healthy = observation->active_nodes >= 2U;

    if (verifier->state == EVENT_OUTCOME_IDLE) {
        if (motion >= EVENT_OUTCOME_LOW_MOTION_THRESHOLD) {
            event_outcome_note_disturbance(verifier, now_ms);
        } else if (verifier->baseline_locked && verifier->recovery_motion_seen &&
                   healthy &&
                   now_ms - verifier->last_disturbance_ms >=
                       EVENT_OUTCOME_BASELINE_HOLDOFF_MS &&
                   fabsf(presence - event_outcome_baseline_presence(verifier)) <=
                       EVENT_OUTCOME_RECOVERY_PRESENCE_TOLERANCE) {
            verifier->baseline_locked = false;
            verifier->recovery_motion_seen = false;
            event_outcome_push_baseline(verifier, presence);
        } else if (!verifier->baseline_locked && healthy &&
                   now_ms - verifier->last_disturbance_ms >=
                       EVENT_OUTCOME_BASELINE_HOLDOFF_MS) {
            event_outcome_push_baseline(verifier, presence);
        }
        return false;
    }

    const uint32_t elapsed_ms = now_ms - verifier->last_update_ms;
    if (healthy && elapsed_ms <= EVENT_OUTCOME_MAX_SAMPLE_INTERVAL_MS) {
        verifier->healthy_ms += elapsed_ms;
        verifier->post_presence_sum += presence;
        verifier->post_presence_samples++;
        if (motion < EVENT_OUTCOME_LOW_MOTION_THRESHOLD) {
            verifier->low_motion_ms += elapsed_ms;
        }
    }
    verifier->last_update_ms = now_ms;

    if (now_ms - verifier->started_ms < EVENT_OUTCOME_VERIFY_MS) {
        return false;
    }

    event_outcome_complete(verifier, now_ms, completed);
    return true;
}

const char *event_outcome_state_name(event_outcome_state_t state)
{
    return state == EVENT_OUTCOME_VERIFYING ? "VERIFYING" : "IDLE";
}

const char *event_outcome_verdict_name(event_outcome_verdict_t verdict)
{
    switch (verdict) {
    case EVENT_OUTCOME_VERDICT_FALL_LIKE_OUTCOME:
        return "FALL_LIKE_OUTCOME";
    case EVENT_OUTCOME_VERDICT_RECOVERED_OR_UNCHANGED:
        return "RECOVERED_OR_UNCHANGED";
    case EVENT_OUTCOME_VERDICT_INSUFFICIENT_EVIDENCE:
        return "INSUFFICIENT_EVIDENCE";
    case EVENT_OUTCOME_VERDICT_NONE:
        break;
    }
    return "NONE";
}

const char *event_outcome_reason_name(event_outcome_reason_t reason)
{
    switch (reason) {
    case EVENT_OUTCOME_REASON_COLLECTING:
        return "COLLECTING";
    case EVENT_OUTCOME_REASON_PERSISTENT_CHANGE_AND_STILLNESS:
        return "PERSISTENT_CHANGE_AND_STILLNESS";
    case EVENT_OUTCOME_REASON_NO_PERSISTENT_CHANGE:
        return "NO_PERSISTENT_CHANGE";
    case EVENT_OUTCOME_REASON_POOR_NODE_HEALTH:
        return "POOR_NODE_HEALTH";
    case EVENT_OUTCOME_REASON_BASELINE_NOT_READY:
        return "BASELINE_NOT_READY";
    case EVENT_OUTCOME_REASON_NONE:
        break;
    }
    return "NONE";
}

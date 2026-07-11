#include "csi_receiver.h"
#include "event_episode.h"
#include "event_outcome.h"
#include "esp_err.h"
#include "esp_wifi.h"
#include "fall_detector.h"
#include "feature_ingress.h"
#include "feature_protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fusion_core.h"
#include "local_change.h"
#include "radio_link.h"
#include "sensing_core.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SENSING_HEALTH_PERIOD_MS 1000U
#define SENSING_PROBE_MAGIC UINT16_C(0x5343)
#define SENSING_PROBE_VERSION UINT8_C(1)
#define SENSING_PROBE_TYPE UINT8_C(1)
#define SENSING_RECEIVER_DRAIN_BATCH 8U
#define SENSING_COORDINATOR_DRAIN_BATCH 8U
#define SENSING_FUSION_REPORT_HZ 10U
#define SENSING_LOCAL_CHANGE_MIN_NODE_WEIGHT 0.50f
#define SENSING_LOCAL_IMPACT_CONTEXT_MS UINT32_C(3000)

_Static_assert(CONFIG_SENSING_TARGET_PPS > 0, "target sensing PPS must be nonzero");
_Static_assert(CONFIG_SENSING_FEATURE_REPORT_HZ > 0, "feature report rate must be nonzero");
_Static_assert(CONFIG_SENSING_CALIBRATION_SECONDS > 0, "calibration duration must be nonzero");
_Static_assert(CONFIG_SENSING_MIN_CALIBRATION_PPS > 0, "calibration PPS must be nonzero");
_Static_assert(SENSING_FUSION_REPORT_HZ > 0, "fusion report rate must be nonzero");
_Static_assert(FUSION_NODE_COUNT == EVENT_EPISODE_NODE_COUNT,
               "fusion and event episode node counts must match");
_Static_assert(FUSION_NODE_COUNT == LOCAL_CHANGE_NODE_COUNT,
               "fusion and local change node counts must match");

#if CONFIG_SENSING_ROLE_COORDINATOR
typedef struct {
    uint16_t magic;
    uint8_t version;
    uint8_t type;
    uint32_t sequence;
    uint32_t timestamp_ms;
} sensing_probe_v1_t;

_Static_assert(sizeof(sensing_probe_v1_t) == 12U, "sensing probe v1 layout changed");
_Static_assert(sizeof(sensing_probe_v1_t) <= 64U, "sensing probe must remain compact");

typedef struct {
    feature_ingress_queue_t ingress;
    fusion_core_t fusion;
    event_episode_tracker_t event_episode;
    event_outcome_verifier_t event_outcome;
    local_change_verifier_t local_change;
    fall_detector_t fall_detector;
    uint8_t expected_macs[FUSION_NODE_COUNT][RADIO_LINK_MAC_LENGTH];
    bool expected_mac_configured[FUSION_NODE_COUNT];
    uint32_t local_impact_context_until_ms;
    uint32_t decode_errors;
    uint32_t rejected_features;
} coordinator_runtime_t;

static coordinator_runtime_t coordinator_runtime;
#endif

#if CONFIG_SENSING_ROLE_RECEIVER
typedef struct {
    csi_frame_queue_t queue;
    sensing_calibrator_t calibrator;
    sensing_pipeline_t pipeline;
    bool calibrated;
    bool feature_pending;
    uint32_t frames_since_health;
    uint32_t latest_csi_pps;
    TickType_t last_health;
    TickType_t last_feature_report;
    TickType_t calibration_started;
    uint32_t calibration_start_overflows;
} receiver_runtime_t;

static receiver_runtime_t receiver_runtime;
#endif

static TickType_t sensing_period_ticks(uint32_t frequency_hz)
{
    const TickType_t ticks =
        (TickType_t)(((uint32_t)configTICK_RATE_HZ + frequency_hz - 1U) / frequency_hz);

    return ticks == 0 ? 1 : ticks;
}

#if CONFIG_SENSING_ROLE_COORDINATOR
static uint32_t sensing_ticks_to_ms(TickType_t ticks)
{
    return (uint32_t)(((uint64_t)ticks * UINT64_C(1000)) / configTICK_RATE_HZ);
}

static void coordinator_receive_feature(const uint8_t source_mac[RADIO_LINK_MAC_LENGTH],
                                        const uint8_t *data,
                                        size_t length,
                                        void *context)
{
    coordinator_runtime_t *runtime = (coordinator_runtime_t *)context;

    if (runtime == NULL || source_mac == NULL || data == NULL ||
        length == 0U || length > FEATURE_INGRESS_MAX_PACKET_SIZE) {
        return;
    }

    feature_ingress_frame_t frame = {
        .length = (uint8_t)length,
        .received_ms = sensing_ticks_to_ms(xTaskGetTickCount()),
    };
    memcpy(frame.source_mac, source_mac, sizeof(frame.source_mac));
    memcpy(frame.payload, data, length);
    feature_ingress_queue_push_drop_oldest(&runtime->ingress, &frame);
}

static void coordinator_runtime_init(coordinator_runtime_t *runtime)
{
    static const char *const configured_macs[FUSION_NODE_COUNT] = {
        CONFIG_SENSING_RECEIVER_1_MAC,
        CONFIG_SENSING_RECEIVER_2_MAC,
        CONFIG_SENSING_RECEIVER_3_MAC,
    };

    feature_ingress_queue_init(&runtime->ingress);
    fusion_core_init(&runtime->fusion);
    event_episode_init(&runtime->event_episode);
    event_outcome_init(&runtime->event_outcome);
    local_change_init(&runtime->local_change);
    fall_detector_init(&runtime->fall_detector);
    for (size_t index = 0; index < FUSION_NODE_COUNT; index++) {
        runtime->expected_mac_configured[index] =
            radio_link_parse_unicast_mac(configured_macs[index],
                                         runtime->expected_macs[index]);
    }
}

static bool coordinator_source_matches_node(const coordinator_runtime_t *runtime,
                                            uint8_t node_id,
                                            const uint8_t source_mac[RADIO_LINK_MAC_LENGTH])
{
    if (node_id == 0U || node_id > FUSION_NODE_COUNT) {
        return false;
    }

    const size_t index = node_id - 1U;
    return runtime->expected_mac_configured[index] &&
           memcmp(runtime->expected_macs[index],
                  source_mac,
                  RADIO_LINK_MAC_LENGTH) == 0;
}

static void coordinator_runtime_drain(coordinator_runtime_t *runtime)
{
    feature_ingress_frame_t frame;

    for (size_t drained = 0;
         drained < SENSING_COORDINATOR_DRAIN_BATCH &&
         feature_ingress_queue_pop(&runtime->ingress, &frame);
         drained++) {
        uint8_t node_id;
        sensing_feature_t feature;

        if (feature_protocol_decode(frame.payload,
                                    frame.length,
                                    &node_id,
                                    &feature) != FEATURE_PROTOCOL_OK) {
            runtime->decode_errors++;
            continue;
        }
        if (!coordinator_source_matches_node(runtime, node_id, frame.source_mac) ||
            !fusion_core_push(&runtime->fusion,
                              node_id,
                              &feature,
                              frame.received_ms)) {
            runtime->rejected_features++;
        }
    }
}

static const char *coordinator_fall_state_name(fall_state_t state)
{
    switch (state) {
    case FALL_STATE_NORMAL:
        return "NORMAL";
    case FALL_STATE_IMPACT_CANDIDATE:
        return "IMPACT_CANDIDATE";
    case FALL_STATE_POST_IMPACT_VERIFY:
        return "POST_IMPACT_VERIFY";
    case FALL_STATE_FALL_SUSPECTED:
        return "FALL_SUSPECTED";
    }
    return "NORMAL";
}

static const char *coordinator_episode_trigger(
    const event_episode_observation_t *observation)
{
    const bool motion =
        observation->motion >= EVENT_EPISODE_MOTION_THRESHOLD;
    const bool impact = observation->active_nodes >= 2U &&
                        observation->impact_nodes >= 2U;

    if (motion && impact) {
        return "MOTION_AND_IMPACT";
    }
    return impact ? "IMPACT_CONSENSUS" : "MOTION";
}

static void coordinator_report_episode_start(
    const event_episode_tracker_t *tracker,
    const event_episode_observation_t *observation,
    uint32_t now_ms)
{
    printf("EVENT,schema=1,event=EPISODE_START,episode_id=%" PRIu32
           ",device_ms=%" PRIu32 ",trigger=%s\n",
           event_episode_active_id(tracker),
           now_ms,
           coordinator_episode_trigger(observation));
}

static void coordinator_report_episode_end(const event_episode_summary_t *summary,
                                           uint32_t now_ms)
{
    printf("EVENT,schema=1,event=EPISODE_END,episode_id=%" PRIu32
           ",device_ms=%" PRIu32 ",close_reason=%s,verdict=%s,reason=%s"
           ",duration_ms=%" PRIu32 ",motion_peak=%.2f,impact_peak=%.2f"
           ",peak_delta_ms=%" PRId32 ",motion_duration_ms=%" PRIu32
           ",node_ratio_median=%.2f,impact_nodes_peak=%u"
           ",node1_motion_peak=%.2f,node1_impact_peak=%.2f"
           ",node2_motion_peak=%.2f,node2_impact_peak=%.2f"
           ",node3_motion_peak=%.2f,node3_impact_peak=%.2f\n",
           summary->id,
           now_ms,
           event_episode_close_reason_name(summary->close_reason),
           event_episode_verdict_name(summary->verdict),
           event_episode_reason_name(summary->reason),
           summary->duration_ms,
           (double)summary->motion_peak,
           (double)summary->impact_peak,
           summary->peak_delta_ms,
           summary->motion_duration_ms,
           (double)summary->node_ratio_median,
           (unsigned int)summary->max_impact_nodes,
           (double)summary->node_motion_peak[0],
           (double)summary->node_impact_peak[0],
           (double)summary->node_motion_peak[1],
           (double)summary->node_impact_peak[1],
           (double)summary->node_motion_peak[2],
           (double)summary->node_impact_peak[2]);
}

static void coordinator_report_outcome_start(
    const event_outcome_verifier_t *verifier,
    uint32_t now_ms)
{
    printf("EVENT,schema=1,event=OUTCOME_START,episode_id=%" PRIu32
           ",device_ms=%" PRIu32 ",baseline_presence=%.2f"
           ",baseline_samples=%" PRIu32 "\n",
           event_outcome_active_episode_id(verifier),
           now_ms,
           (double)event_outcome_baseline_presence(verifier),
           event_outcome_baseline_samples(verifier));
}

static void coordinator_report_outcome_end(const event_outcome_summary_t *summary,
                                           uint32_t now_ms)
{
    printf("EVENT,schema=1,event=OUTCOME_END,episode_id=%" PRIu32
           ",device_ms=%" PRIu32 ",outcome=%s,reason=%s"
           ",duration_ms=%" PRIu32 ",baseline_presence=%.2f"
           ",baseline_samples=%" PRIu32 ",post_presence_avg=%.2f"
           ",presence_delta=%.2f,low_motion_ratio=%.2f,healthy_ratio=%.2f\n",
           summary->episode_id,
           now_ms,
           event_outcome_verdict_name(summary->verdict),
           event_outcome_reason_name(summary->reason),
           summary->duration_ms,
           (double)summary->baseline_presence,
           summary->baseline_samples,
           (double)summary->post_presence_avg,
           (double)summary->presence_delta,
           (double)summary->low_motion_ratio,
           (double)summary->healthy_ratio);
}

static void coordinator_report_local_change_start(
    const local_change_summary_t *summary,
    uint32_t now_ms)
{
    printf("EVENT,schema=1,event=LOCAL_CHANGE_START,local_id=%" PRIu32
           ",node=%u,device_ms=%" PRIu32 ",baseline_presence=%.2f"
           ",baseline_samples=%" PRIu32 ",impact_context=%u"
           ",scene_occupied_before=%u\n",
           summary->id,
           (unsigned int)summary->node,
           now_ms,
           (double)summary->baseline_presence,
           summary->baseline_samples,
           summary->impact_context ? 1U : 0U,
           summary->scene_occupied_before ? 1U : 0U);
}

static void coordinator_report_local_change_end(
    const local_change_summary_t *summary,
    uint32_t now_ms)
{
    const bool persistent =
        summary->verdict == LOCAL_CHANGE_VERDICT_LOCAL_PERSISTENT_CHANGE;
    const char *semantic =
        persistent ? (local_change_summary_is_object_topple_candidate(summary)
                          ? "OBJECT_TOPPLE"
                          : "STATIC_OBJECT_CHANGE")
                   : "NONE";

    printf("EVENT,schema=1,event=LOCAL_CHANGE_END,local_id=%" PRIu32
           ",node=%u,device_ms=%" PRIu32 ",outcome=%s,semantic=%s,reason=%s"
           ",duration_ms=%" PRIu32 ",baseline_presence=%.2f"
           ",baseline_samples=%" PRIu32 ",post_presence_avg=%.2f"
           ",presence_delta=%.2f,persistent_ratio=%.2f"
           ",low_motion_ratio=%.2f,healthy_ratio=%.2f,impact_context=%u"
           ",scene_occupied_before=%u\n",
           summary->id,
           (unsigned int)summary->node,
           now_ms,
           local_change_verdict_name(summary->verdict),
           semantic,
           local_change_reason_name(summary->reason),
           summary->duration_ms,
           (double)summary->baseline_presence,
           summary->baseline_samples,
           (double)summary->post_presence_avg,
           (double)summary->presence_delta,
           (double)summary->persistent_ratio,
           (double)summary->low_motion_ratio,
           (double)summary->healthy_ratio,
           summary->impact_context ? 1U : 0U,
           summary->scene_occupied_before ? 1U : 0U);
}

static bool sensing_deadline_active(uint32_t now_ms, uint32_t deadline_ms)
{
    return deadline_ms != 0U && (int32_t)(deadline_ms - now_ms) >= 0;
}

static void coordinator_runtime_report_fusion(coordinator_runtime_t *runtime,
                                              uint32_t now_ms)
{
    fusion_snapshot_t snapshot;

    fusion_core_snapshot(&runtime->fusion, now_ms, &snapshot);
    const fall_observation_t observation = {
        .motion = snapshot.motion,
        .presence = snapshot.presence,
        .impact_nodes = snapshot.impact_nodes,
        .active_nodes = snapshot.active_nodes,
        .degraded = snapshot.degraded,
    };
    const fall_state_t state =
        fall_detector_update(&runtime->fall_detector, &observation, now_ms);
    event_episode_observation_t episode_observation = {
        .motion = snapshot.motion,
        .impact = snapshot.impact,
        .impact_nodes = snapshot.impact_nodes,
        .active_nodes = snapshot.active_nodes,
    };
    memcpy(episode_observation.node_motion,
           snapshot.node_motion,
           sizeof(episode_observation.node_motion));
    memcpy(episode_observation.node_impact,
           snapshot.node_impact,
           sizeof(episode_observation.node_impact));

    const event_episode_state_t previous_episode_state =
        event_episode_state(&runtime->event_episode);
    event_episode_summary_t completed_episode;
    const bool episode_completed =
        event_episode_update(&runtime->event_episode,
                             &episode_observation,
                             now_ms,
                             &completed_episode);
    const bool episode_started =
        previous_episode_state == EVENT_EPISODE_IDLE &&
        event_episode_state(&runtime->event_episode) == EVENT_EPISODE_ACTIVE;
    if (snapshot.active_nodes >= 2U && snapshot.impact_nodes >= 2U) {
        runtime->local_impact_context_until_ms =
            now_ms + SENSING_LOCAL_IMPACT_CONTEXT_MS;
    }
    if (episode_completed && completed_episode.max_impact_nodes >= 2U) {
        runtime->local_impact_context_until_ms =
            now_ms + SENSING_LOCAL_IMPACT_CONTEXT_MS;
    }
    if (snapshot.motion >= EVENT_OUTCOME_LOW_MOTION_THRESHOLD) {
        event_outcome_note_disturbance(&runtime->event_outcome, now_ms);
    }

    const bool outcome_started =
        episode_completed &&
        event_outcome_begin(&runtime->event_outcome,
                            completed_episode.id,
                            completed_episode.motion_peak,
                            completed_episode.motion_duration_ms,
                            completed_episode.max_impact_nodes,
                            local_change_state(&runtime->local_change) ==
                                LOCAL_CHANGE_VERIFYING,
                            now_ms);
    const event_outcome_observation_t outcome_observation = {
        .motion = snapshot.motion,
        .presence = snapshot.presence,
        .active_nodes = snapshot.active_nodes,
    };
    event_outcome_summary_t completed_outcome;
    const bool outcome_completed =
        event_outcome_update(&runtime->event_outcome,
                             &outcome_observation,
                             now_ms,
                             &completed_outcome);
    local_change_observation_t local_observation = {
        .motion = snapshot.motion,
        .impact_context = sensing_deadline_active(
            now_ms, runtime->local_impact_context_until_ms),
    };
    memcpy(local_observation.node_presence,
           snapshot.node_presence,
           sizeof(local_observation.node_presence));
    for (uint8_t node_id = 1U; node_id <= FUSION_NODE_COUNT; node_id++) {
        local_observation.node_active[node_id - 1U] =
            fusion_core_node_status(&runtime->fusion, node_id, now_ms) ==
                FUSION_NODE_ACTIVE &&
            now_ms - runtime->fusion.nodes[node_id - 1U].received_ms <=
                LOCAL_CHANGE_MAX_SAMPLE_INTERVAL_MS &&
            snapshot.node_weight[node_id - 1U] >=
                SENSING_LOCAL_CHANGE_MIN_NODE_WEIGHT;
    }
    local_change_event_t local_event;
    const bool local_event_emitted =
        local_change_update(&runtime->local_change,
                            &local_observation,
                            now_ms,
                            &local_event);
    const uint32_t episode_id =
        episode_completed ? completed_episode.id
                          : event_episode_active_id(&runtime->event_episode);
    const event_episode_verdict_t report_verdict =
        episode_completed ? completed_episode.verdict
                          : EVENT_EPISODE_VERDICT_NONE;
    const event_episode_reason_t report_reason =
        episode_completed
            ? completed_episode.reason
            : (event_episode_state(&runtime->event_episode) ==
                       EVENT_EPISODE_ACTIVE
                   ? EVENT_EPISODE_REASON_COLLECTING
                   : EVENT_EPISODE_REASON_NONE);
    const uint32_t outcome_episode_id =
        outcome_completed
            ? completed_outcome.episode_id
            : event_outcome_active_episode_id(&runtime->event_outcome);
    const event_outcome_verdict_t outcome_verdict =
        outcome_completed ? completed_outcome.verdict
                          : EVENT_OUTCOME_VERDICT_NONE;
    const event_outcome_reason_t outcome_reason =
        outcome_completed
            ? completed_outcome.reason
            : (event_outcome_state(&runtime->event_outcome) ==
                       EVENT_OUTCOME_VERIFYING
                   ? EVENT_OUTCOME_REASON_COLLECTING
                   : EVENT_OUTCOME_REASON_NONE);
    const bool local_completed =
        local_event_emitted && local_event.type == LOCAL_CHANGE_EVENT_END;
    const uint32_t local_id =
        local_completed ? local_event.summary.id
                        : local_change_active_id(&runtime->local_change);
    const uint8_t local_node =
        local_completed ? local_event.summary.node
                        : local_change_active_node(&runtime->local_change);
    const local_change_verdict_t local_verdict =
        local_completed ? local_event.summary.verdict
                        : LOCAL_CHANGE_VERDICT_NONE;
    const local_change_reason_t local_reason =
        local_completed
            ? local_event.summary.reason
            : (local_change_state(&runtime->local_change) ==
                       LOCAL_CHANGE_VERIFYING
                   ? LOCAL_CHANGE_REASON_COLLECTING
                   : LOCAL_CHANGE_REASON_NONE);

    if (episode_started) {
        coordinator_report_episode_start(&runtime->event_episode,
                                         &episode_observation,
                                         now_ms);
    }
    if (episode_completed) {
        coordinator_report_episode_end(&completed_episode, now_ms);
    }
    if (outcome_started) {
        coordinator_report_outcome_start(&runtime->event_outcome, now_ms);
    }
    if (local_event_emitted && local_event.type == LOCAL_CHANGE_EVENT_START) {
        coordinator_report_local_change_start(&local_event.summary, now_ms);
    }

    printf("FUSION,motion=%.2f,presence=%.2f,impact=%.2f,active=%u,stale=%u"
           ",offline=%u,impact_nodes=%u,degraded=%u"
           ",node1_motion=%.2f,node1_presence=%.2f,node1_impact=%.2f,node1_weight=%.2f"
           ",node2_motion=%.2f,node2_presence=%.2f,node2_impact=%.2f,node2_weight=%.2f"
           ",node3_motion=%.2f,node3_presence=%.2f,node3_impact=%.2f,node3_weight=%.2f"
           ",state=%s"
           ",device_ms=%" PRIu32 ",episode_id=%" PRIu32 ",episode=%s"
           ",verdict=%s,reason=%s,outcome_episode_id=%" PRIu32
           ",outcome_state=%s,outcome_verdict=%s,outcome_reason=%s"
           ",local_id=%" PRIu32 ",local_state=%s,local_node=%u"
           ",local_verdict=%s,local_reason=%s\n",
           (double)snapshot.motion,
           (double)snapshot.presence,
           (double)snapshot.impact,
           (unsigned int)snapshot.active_nodes,
           (unsigned int)snapshot.stale_nodes,
           (unsigned int)snapshot.offline_nodes,
           (unsigned int)snapshot.impact_nodes,
           snapshot.degraded ? 1U : 0U,
           (double)snapshot.node_motion[0],
           (double)snapshot.node_presence[0],
           (double)snapshot.node_impact[0],
           (double)snapshot.node_weight[0],
           (double)snapshot.node_motion[1],
           (double)snapshot.node_presence[1],
           (double)snapshot.node_impact[1],
           (double)snapshot.node_weight[1],
           (double)snapshot.node_motion[2],
           (double)snapshot.node_presence[2],
           (double)snapshot.node_impact[2],
           (double)snapshot.node_weight[2],
           coordinator_fall_state_name(state),
           now_ms,
           episode_id,
           event_episode_state_name(event_episode_state(&runtime->event_episode)),
           event_episode_verdict_name(report_verdict),
           event_episode_reason_name(report_reason),
           outcome_episode_id,
           event_outcome_state_name(event_outcome_state(&runtime->event_outcome)),
           event_outcome_verdict_name(outcome_verdict),
           event_outcome_reason_name(outcome_reason),
           local_id,
           local_change_state_name(local_change_state(&runtime->local_change)),
           (unsigned int)local_node,
           local_change_verdict_name(local_verdict),
           local_change_reason_name(local_reason));

    if (outcome_completed) {
        coordinator_report_outcome_end(&completed_outcome, now_ms);
    }
    if (local_completed) {
        coordinator_report_local_change_end(&local_event.summary, now_ms);
    }
}

static void coordinator_runtime_run(void)
{
    const TickType_t send_period = sensing_period_ticks(CONFIG_SENSING_TARGET_PPS);
    const TickType_t health_period = pdMS_TO_TICKS(SENSING_HEALTH_PERIOD_MS);
    const TickType_t fusion_period = sensing_period_ticks(SENSING_FUSION_REPORT_HZ);
    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_health = last_wake;
    TickType_t last_fusion = last_wake;
    uint32_t sequence = 0;
    uint32_t attempts_since_health = 0;
    uint32_t send_failures = 0;
    uint32_t send_busy = 0;
    int32_t last_send_error = 0;
    coordinator_runtime_t *runtime = &coordinator_runtime;

    coordinator_runtime_init(runtime);
    ESP_ERROR_CHECK(radio_link_register_receive_callback(coordinator_receive_feature,
                                                         runtime));

    for (;;) {
        sensing_probe_v1_t probe = {
            .magic = SENSING_PROBE_MAGIC,
            .version = SENSING_PROBE_VERSION,
            .type = SENSING_PROBE_TYPE,
        };

        vTaskDelayUntil(&last_wake, send_period);
        probe.sequence = sequence++;
        probe.timestamp_ms = sensing_ticks_to_ms(xTaskGetTickCount());
        attempts_since_health++;
        const esp_err_t send_result =
            radio_link_send_broadcast(&probe, sizeof(probe));
        if (send_result == ESP_ERR_TIMEOUT) {
            send_busy++;
        } else if (send_result != ESP_OK) {
            send_failures++;
            last_send_error = (int32_t)send_result;
        }

        const TickType_t now = xTaskGetTickCount();
        coordinator_runtime_drain(runtime);
        if (now - last_fusion >= fusion_period) {
            coordinator_runtime_report_fusion(runtime, sensing_ticks_to_ms(now));
            last_fusion = now;
        }
        if (now - last_health >= health_period) {
            printf("HEALTH,role=coordinator,tx_pps=%" PRIu32
                   ",send_failures=%" PRIu32 ",send_busy=%" PRIu32
                   ",last_send_error=%" PRId32
                   ",ingress_overflows=%" PRIu32
                   ",decode_errors=%" PRIu32 ",rejected_features=%" PRIu32 "\n",
                   attempts_since_health,
                   send_failures,
                   send_busy,
                   last_send_error,
                   feature_ingress_queue_overflows(&runtime->ingress),
                   runtime->decode_errors,
                   runtime->rejected_features);
            attempts_since_health = 0;
            last_health = now;
        }
    }
}
#endif

#if CONFIG_SENSING_ROLE_RECEIVER
static void receiver_runtime_restart_calibration(receiver_runtime_t *runtime, TickType_t now)
{
    sensing_calibrator_init(&runtime->calibrator);
    runtime->calibration_started = now;
    runtime->calibration_start_overflows = csi_frame_queue_overflows(&runtime->queue);
}

static void receiver_runtime_finish_calibration(receiver_runtime_t *runtime, TickType_t now)
{
    sensing_calibration_t calibration = {0};
    const uint32_t frames = runtime->calibrator.valid_frames;
    const TickType_t elapsed = now - runtime->calibration_started;
    const uint32_t overflows =
        csi_frame_queue_overflows(&runtime->queue) - runtime->calibration_start_overflows;
    const float packet_rate =
        elapsed == 0
            ? 0.0f
            : (float)(((double)frames * (double)configTICK_RATE_HZ) / (double)elapsed);
    const bool ready =
        frames >= SENSING_MIN_CALIBRATION_FRAMES &&
        packet_rate >= (float)CONFIG_SENSING_MIN_CALIBRATION_PPS &&
        overflows == 0U &&
        sensing_calibrator_finalize(&runtime->calibrator, &calibration) &&
        sensing_pipeline_init(&runtime->pipeline, &calibration);

    printf("CALIBRATION,node=%d,status=%s,frames=%" PRIu32
           ",csi_pps=%.2f,overflows=%" PRIu32
           ",healthy=%u,dead=%u,saturated=%u,noisy=%u\n",
           CONFIG_SENSING_NODE_ID,
           ready ? "ready" : "failed",
           frames,
           (double)packet_rate,
           overflows,
           (unsigned)calibration.healthy_candidates,
           (unsigned)calibration.rejected_dead,
           (unsigned)calibration.rejected_saturated,
           (unsigned)calibration.rejected_noisy);
    if (ready) {
        runtime->calibrated = true;
    } else {
        receiver_runtime_restart_calibration(runtime, now);
    }
}

static void receiver_runtime_process_frame(receiver_runtime_t *runtime,
                                           const sensing_csi_frame_t *frame)
{
    runtime->frames_since_health++;
    if (!runtime->calibrated) {
        (void)sensing_calibrator_push(&runtime->calibrator, frame);
        return;
    }

    if (sensing_pipeline_push(&runtime->pipeline, frame)) {
        runtime->feature_pending = true;
    }
}

static void receiver_runtime_check_calibration(receiver_runtime_t *runtime, TickType_t now)
{
    if (!runtime->calibrated &&
        now - runtime->calibration_started >=
            pdMS_TO_TICKS(CONFIG_SENSING_CALIBRATION_SECONDS * 1000U)) {
        receiver_runtime_finish_calibration(runtime, now);
    }
}

static float receiver_runtime_packet_rate(const receiver_runtime_t *runtime, TickType_t now)
{
    const TickType_t elapsed = now - runtime->last_health;

    return elapsed == 0
               ? (float)runtime->latest_csi_pps
               : (float)(((double)runtime->frames_since_health * (double)configTICK_RATE_HZ) /
                         (double)elapsed);
}

static bool receiver_runtime_get_feature(receiver_runtime_t *runtime,
                                         TickType_t now,
                                         sensing_feature_t *feature)
{
    if (!runtime->calibrated || !sensing_pipeline_get_feature(&runtime->pipeline, feature)) {
        return false;
    }

    feature->packet_rate = receiver_runtime_packet_rate(runtime, now);
    const float receive_ratio = feature->packet_rate / (float)CONFIG_SENSING_TARGET_PPS;
    feature->loss_rate = receive_ratio >= 1.0f ? 0.0f : 1.0f - receive_ratio;
    if (runtime->frames_since_health == 0U) {
        feature->quality_score = 0.0f;
    }
    return true;
}

static void receiver_runtime_report_feature(receiver_runtime_t *runtime, TickType_t now)
{
    sensing_feature_t feature;
    sensing_diagnostic_t diagnostic;
    uint8_t packet[FEATURE_PROTOCOL_V1_PACKET_SIZE];

    if (!runtime->feature_pending || !receiver_runtime_get_feature(runtime, now, &feature)) {
        return;
    }
    if (!sensing_pipeline_get_diagnostic(&runtime->pipeline, &diagnostic)) {
        return;
    }
    if (feature_protocol_encode(CONFIG_SENSING_NODE_ID, &feature, packet, sizeof(packet)) ==
        FEATURE_PROTOCOL_OK) {
        (void)radio_link_send_coordinator(packet, sizeof(packet));
    }

    printf("FEATURE,node=%d,motion=%.2f,presence=%.2f,impact=%.2f,baseline=%.2f,phase=%.2f"
           ",dist_peak=%.2f,common_peak=%.2f,spatial_peak=%.2f,rssi_delta=%.2f\n",
           CONFIG_SENSING_NODE_ID,
           (double)feature.motion_score,
           (double)feature.presence_score,
           (double)feature.impact_score,
           (double)feature.baseline_distance,
           (double)feature.phase_acceleration_peak,
           (double)diagnostic.distance_peak,
           (double)diagnostic.common_mode_peak,
           (double)diagnostic.spatial_residual_peak,
           (double)feature.rssi_delta);
    runtime->feature_pending = false;
}

static void receiver_runtime_report_health(receiver_runtime_t *runtime, TickType_t now)
{
    sensing_feature_t feature = {0};

    const float packet_rate = receiver_runtime_packet_rate(runtime, now);
    runtime->latest_csi_pps = (uint32_t)(packet_rate + 0.5f);
    if (!receiver_runtime_get_feature(runtime, now, &feature)) {
        feature.loss_rate =
            packet_rate >= (float)CONFIG_SENSING_TARGET_PPS
                ? 0.0f
                : 1.0f - packet_rate / (float)CONFIG_SENSING_TARGET_PPS;
    }
    printf("HEALTH,role=receiver,node=%d,csi_pps=%" PRIu32
           ",loss=%.2f,quality=%.2f,overflows=%" PRIu32 "\n",
           CONFIG_SENSING_NODE_ID,
           runtime->latest_csi_pps,
           (double)feature.loss_rate,
           (double)feature.quality_score,
           csi_frame_queue_overflows(&runtime->queue));
    runtime->frames_since_health = 0;
    runtime->last_health = now;
}

static void receiver_runtime_run(void)
{
    const TickType_t feature_period = sensing_period_ticks(CONFIG_SENSING_FEATURE_REPORT_HZ);
    const TickType_t health_period = pdMS_TO_TICKS(SENSING_HEALTH_PERIOD_MS);
    const TickType_t idle_delay = sensing_period_ticks(1000U);
    receiver_runtime_t *runtime = &receiver_runtime;

    runtime->last_health = xTaskGetTickCount();
    const TickType_t feature_slot_offset =
        (feature_period * (CONFIG_SENSING_NODE_ID - 1U)) / FUSION_NODE_COUNT;
    runtime->last_feature_report =
        runtime->last_health - feature_period + feature_slot_offset;
    receiver_runtime_restart_calibration(runtime, runtime->last_health);

    for (;;) {
        sensing_csi_frame_t frame;
        bool received_frame = false;

        size_t frames_drained = 0;
        while (frames_drained < SENSING_RECEIVER_DRAIN_BATCH &&
               csi_frame_queue_pop(&runtime->queue, &frame)) {
            received_frame = true;
            frames_drained++;
            receiver_runtime_process_frame(runtime, &frame);
        }

        const TickType_t now = xTaskGetTickCount();
        receiver_runtime_check_calibration(runtime, now);
        if (now - runtime->last_feature_report >= feature_period) {
            receiver_runtime_report_feature(runtime, now);
            runtime->last_feature_report = now;
        }
        if (now - runtime->last_health >= health_period) {
            receiver_runtime_report_health(runtime, now);
        }
        if (!received_frame) {
            vTaskDelay(idle_delay);
        }
    }
}

static void receiver_csi_init(void)
{
    const wifi_csi_config_t csi_config = {
        .lltf_en = true,
        .htltf_en = true,
        .stbc_htltf2_en = true,
        .ltf_merge_en = true,
        .channel_filter_en = true,
        .manu_scale = false,
        .shift = 0,
        .dump_ack_en = false,
    };
    uint8_t coordinator_mac[RADIO_LINK_MAC_LENGTH];

    ESP_ERROR_CHECK(radio_link_get_coordinator_mac(coordinator_mac));
    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi_config));
    ESP_ERROR_CHECK(csi_receiver_register(&receiver_runtime.queue, coordinator_mac));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
}
#endif

void app_main(void)
{
#if CONFIG_SENSING_ROLE_COORDINATOR
    ESP_ERROR_CHECK(radio_link_init(RADIO_LINK_ROLE_COORDINATOR,
                                    CONFIG_SENSING_WIFI_CHANNEL,
                                    CONFIG_SENSING_COORDINATOR_MAC));
    coordinator_runtime_run();
#elif CONFIG_SENSING_ROLE_RECEIVER
    csi_frame_queue_init(&receiver_runtime.queue);
    ESP_ERROR_CHECK(radio_link_init(RADIO_LINK_ROLE_RECEIVER,
                                    CONFIG_SENSING_WIFI_CHANNEL,
                                    CONFIG_SENSING_COORDINATOR_MAC));
    receiver_csi_init();
    receiver_runtime_run();
#else
#error "A sensing role must be selected"
#endif
}

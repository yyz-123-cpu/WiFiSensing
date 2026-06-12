#include "csi_receiver.h"
#include "esp_err.h"
#include "esp_wifi.h"
#include "feature_protocol.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "radio_link.h"
#include "sensing_core.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define SENSING_HEALTH_PERIOD_MS 1000U
#define SENSING_PROBE_MAGIC UINT16_C(0x5343)
#define SENSING_PROBE_VERSION UINT8_C(1)
#define SENSING_PROBE_TYPE UINT8_C(1)
#define SENSING_RECEIVER_DRAIN_BATCH 8U

_Static_assert(CONFIG_SENSING_TARGET_PPS > 0, "target sensing PPS must be nonzero");
_Static_assert(CONFIG_SENSING_FEATURE_REPORT_HZ > 0, "feature report rate must be nonzero");
_Static_assert(CONFIG_SENSING_CALIBRATION_SECONDS > 0, "calibration duration must be nonzero");
_Static_assert(CONFIG_SENSING_MIN_CALIBRATION_PPS > 0, "calibration PPS must be nonzero");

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

static void coordinator_runtime_run(void)
{
    const TickType_t send_period = sensing_period_ticks(CONFIG_SENSING_TARGET_PPS);
    const TickType_t health_period = pdMS_TO_TICKS(SENSING_HEALTH_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_health = last_wake;
    uint32_t sequence = 0;
    uint32_t attempts_since_health = 0;
    uint32_t send_failures = 0;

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
        if (radio_link_send_broadcast(&probe, sizeof(probe)) != ESP_OK) {
            send_failures++;
        }

        const TickType_t now = xTaskGetTickCount();
        if (now - last_health >= health_period) {
            printf("HEALTH,role=coordinator,tx_pps=%" PRIu32 ",send_failures=%" PRIu32 "\n",
                   attempts_since_health,
                   send_failures);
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
    sensing_calibration_t calibration;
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
           ",csi_pps=%.2f,overflows=%" PRIu32 "\n",
           CONFIG_SENSING_NODE_ID,
           ready ? "ready" : "failed",
           frames,
           (double)packet_rate,
           overflows);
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
    runtime->last_feature_report = runtime->last_health;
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

#include "csi_receiver.h"

#include "esp_wifi.h"

#include <stdatomic.h>
#include <string.h>

typedef struct {
    _Atomic(csi_frame_queue_t *) queue;
    atomic_uchar source_mac[6];
    atomic_uint sequence;
} csi_receiver_context_t;

_Static_assert(ATOMIC_POINTER_LOCK_FREE == 2,
               "CSI callback requires lock-free pointer atomics");
_Static_assert(ATOMIC_CHAR_LOCK_FREE == 2,
               "CSI callback requires lock-free byte atomics");

static csi_receiver_context_t csi_receiver_context;

static void csi_receiver_rx_callback(void *ctx, wifi_csi_info_t *info)
{
    csi_receiver_context_t *receiver = (csi_receiver_context_t *)ctx;

    if (receiver == NULL || info == NULL || info->buf == NULL) {
        return;
    }

    csi_frame_queue_t *queue =
        atomic_load_explicit(&receiver->queue, memory_order_acquire);
    if (queue == NULL) {
        return;
    }
    for (size_t index = 0; index < sizeof(info->mac); index++) {
        if (info->mac[index] !=
            atomic_load_explicit(&receiver->source_mac[index], memory_order_relaxed)) {
            return;
        }
    }

    uint16_t csi_len = info->len;
    if (csi_len > SENSING_MAX_CSI_BYTES) {
        csi_len = SENSING_MAX_CSI_BYTES;
    }
    csi_len = (uint16_t)(csi_len & UINT16_C(0xfffe));
    if (csi_len == 0U) {
        return;
    }

    sensing_csi_frame_t frame = {0};
    frame.sequence = atomic_fetch_add_explicit(&receiver->sequence, 1U, memory_order_relaxed);
    frame.timestamp_us = info->rx_ctrl.timestamp;
    frame.rssi = info->rx_ctrl.rssi;
    frame.noise_floor = info->rx_ctrl.noise_floor;
    frame.csi_len = csi_len;
    frame.first_word_invalid = info->first_word_invalid;
    memcpy(frame.source_mac, info->mac, sizeof(frame.source_mac));
    memcpy(frame.csi, info->buf, csi_len);

    csi_frame_queue_push_drop_oldest(queue, &frame);
}

esp_err_t csi_receiver_register(csi_frame_queue_t *queue, const uint8_t source_mac[6])
{
    if (queue == NULL || source_mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (atomic_load_explicit(&csi_receiver_context.queue, memory_order_acquire) != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    for (size_t index = 0; index < sizeof(csi_receiver_context.source_mac); index++) {
        atomic_store_explicit(&csi_receiver_context.source_mac[index],
                              source_mac[index],
                              memory_order_relaxed);
    }
    atomic_store_explicit(&csi_receiver_context.sequence, 0U, memory_order_relaxed);
    atomic_store_explicit(&csi_receiver_context.queue, queue, memory_order_release);

    const esp_err_t result =
        esp_wifi_set_csi_rx_cb(csi_receiver_rx_callback, &csi_receiver_context);
    if (result != ESP_OK) {
        atomic_store_explicit(&csi_receiver_context.queue, NULL, memory_order_release);
        for (size_t index = 0; index < sizeof(csi_receiver_context.source_mac); index++) {
            atomic_store_explicit(&csi_receiver_context.source_mac[index],
                                  0U,
                                  memory_order_relaxed);
        }
    }
    return result;
}

esp_err_t csi_receiver_unregister(void)
{
    const esp_err_t result = esp_wifi_set_csi_rx_cb(NULL, NULL);

    atomic_store_explicit(&csi_receiver_context.queue, NULL, memory_order_release);
    for (size_t index = 0; index < sizeof(csi_receiver_context.source_mac); index++) {
        atomic_store_explicit(&csi_receiver_context.source_mac[index], 0U, memory_order_relaxed);
    }
    atomic_store_explicit(&csi_receiver_context.sequence, 0U, memory_order_relaxed);
    return result;
}

#ifndef CSI_RECEIVER_H
#define CSI_RECEIVER_H

#include "sensing_core.h"

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

#define CSI_FRAME_QUEUE_CAPACITY 16U
#define CSI_FRAME_QUEUE_FRAME_WORDS \
    ((sizeof(sensing_csi_frame_t) + sizeof(unsigned int) - 1U) / sizeof(unsigned int))

_Static_assert(sizeof(unsigned int) == sizeof(uint32_t),
               "csi queue requires 32-bit unsigned int");
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "csi queue requires lock-free 32-bit atomics");

typedef struct {
    atomic_uint state;
    atomic_uint frame_words[CSI_FRAME_QUEUE_FRAME_WORDS];
} csi_frame_queue_slot_t;

typedef struct {
    csi_frame_queue_slot_t slots[CSI_FRAME_QUEUE_CAPACITY];
    atomic_uint published;
    atomic_uint consumed;
    atomic_uint overflows;
} csi_frame_queue_t;

void csi_frame_queue_init(csi_frame_queue_t *queue);
void csi_frame_queue_push_drop_oldest(csi_frame_queue_t *queue,
                                      const sensing_csi_frame_t *frame);
bool csi_frame_queue_pop(csi_frame_queue_t *queue, sensing_csi_frame_t *frame);
uint32_t csi_frame_queue_overflows(const csi_frame_queue_t *queue);

#ifdef ESP_PLATFORM
#include "esp_err.h"

esp_err_t csi_receiver_register(csi_frame_queue_t *queue, const uint8_t source_mac[6]);
esp_err_t csi_receiver_unregister(void);
#endif

#endif

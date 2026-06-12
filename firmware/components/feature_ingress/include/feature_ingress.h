#ifndef FEATURE_INGRESS_H
#define FEATURE_INGRESS_H

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

#define FEATURE_INGRESS_QUEUE_CAPACITY 16U
#define FEATURE_INGRESS_MAX_PACKET_SIZE 64U

typedef struct {
    uint8_t source_mac[6];
    uint8_t payload[FEATURE_INGRESS_MAX_PACKET_SIZE];
    uint8_t length;
    uint32_t received_ms;
} feature_ingress_frame_t;

#define FEATURE_INGRESS_FRAME_WORDS \
    ((sizeof(feature_ingress_frame_t) + sizeof(unsigned int) - 1U) / sizeof(unsigned int))

_Static_assert(sizeof(unsigned int) == sizeof(uint32_t),
               "feature ingress queue requires 32-bit unsigned int");
_Static_assert(ATOMIC_INT_LOCK_FREE == 2,
               "feature ingress queue requires lock-free 32-bit atomics");

typedef struct {
    atomic_uint state;
    atomic_uint frame_words[FEATURE_INGRESS_FRAME_WORDS];
} feature_ingress_slot_t;

typedef struct {
    feature_ingress_slot_t slots[FEATURE_INGRESS_QUEUE_CAPACITY];
    atomic_uint published;
    atomic_uint consumed;
    atomic_uint overflows;
} feature_ingress_queue_t;

void feature_ingress_queue_init(feature_ingress_queue_t *queue);
void feature_ingress_queue_push_drop_oldest(feature_ingress_queue_t *queue,
                                            const feature_ingress_frame_t *frame);
bool feature_ingress_queue_pop(feature_ingress_queue_t *queue,
                               feature_ingress_frame_t *frame);
uint32_t feature_ingress_queue_overflows(const feature_ingress_queue_t *queue);

#endif

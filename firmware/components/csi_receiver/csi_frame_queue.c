#include "csi_receiver.h"

#include <stddef.h>
#include <string.h>

#define CSI_FRAME_QUEUE_STATE_SHIFT 2U
#define CSI_FRAME_QUEUE_STATE_MASK UINT32_C(0x3)
#define CSI_FRAME_QUEUE_STATE_WRITING UINT32_C(0)
#define CSI_FRAME_QUEUE_STATE_READY UINT32_C(1)
#define CSI_FRAME_QUEUE_STATE_READING UINT32_C(2)
#define CSI_FRAME_QUEUE_STATE_CONSUMED UINT32_C(3)

static uint32_t csi_frame_queue_state(uint32_t ticket, uint32_t state)
{
    return (ticket << CSI_FRAME_QUEUE_STATE_SHIFT) | state;
}

static bool csi_frame_queue_state_is_unread(uint32_t state, uint32_t ticket)
{
    const uint32_t expected_ticket =
        csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_WRITING);
    const uint32_t state_kind = state & CSI_FRAME_QUEUE_STATE_MASK;

    return (state & ~CSI_FRAME_QUEUE_STATE_MASK) == expected_ticket &&
           (state_kind == CSI_FRAME_QUEUE_STATE_READY ||
            state_kind == CSI_FRAME_QUEUE_STATE_READING);
}

static size_t csi_frame_queue_word_size(size_t offset)
{
    const size_t remaining = sizeof(sensing_csi_frame_t) - offset;

    return remaining < sizeof(unsigned int) ? remaining : sizeof(unsigned int);
}

void csi_frame_queue_init(csi_frame_queue_t *queue)
{
    if (queue == NULL) {
        return;
    }

    for (size_t slot_index = 0; slot_index < CSI_FRAME_QUEUE_CAPACITY; slot_index++) {
        csi_frame_queue_slot_t *slot = &queue->slots[slot_index];

        atomic_init(&slot->state, CSI_FRAME_QUEUE_STATE_WRITING);
        for (size_t word_index = 0; word_index < CSI_FRAME_QUEUE_FRAME_WORDS; word_index++) {
            atomic_init(&slot->frame_words[word_index], 0U);
        }
    }
    atomic_init(&queue->published, 0U);
    atomic_init(&queue->consumed, 0U);
    atomic_init(&queue->overflows, 0U);
}

void csi_frame_queue_push_drop_oldest(csi_frame_queue_t *queue,
                                      const sensing_csi_frame_t *frame)
{
    if (queue == NULL || frame == NULL) {
        return;
    }

    const uint32_t ticket = atomic_load_explicit(&queue->published, memory_order_relaxed);
    csi_frame_queue_slot_t *slot = &queue->slots[ticket % CSI_FRAME_QUEUE_CAPACITY];
    const uint32_t old_state = atomic_exchange_explicit(
        &slot->state,
        csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_WRITING),
        memory_order_seq_cst);

    if (csi_frame_queue_state_is_unread(old_state, ticket - CSI_FRAME_QUEUE_CAPACITY)) {
        atomic_fetch_add_explicit(&queue->overflows, 1U, memory_order_relaxed);
    }

    const unsigned char *frame_bytes = (const unsigned char *)frame;
    for (size_t word_index = 0; word_index < CSI_FRAME_QUEUE_FRAME_WORDS; word_index++) {
        const size_t offset = word_index * sizeof(unsigned int);
        unsigned int word = 0U;

        memcpy(&word, frame_bytes + offset, csi_frame_queue_word_size(offset));
        atomic_store_explicit(&slot->frame_words[word_index], word, memory_order_relaxed);
    }

    atomic_store_explicit(&slot->state,
                          csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_READY),
                          memory_order_seq_cst);
    atomic_store_explicit(&queue->published, ticket + 1U, memory_order_release);
}

bool csi_frame_queue_pop(csi_frame_queue_t *queue, sensing_csi_frame_t *frame)
{
    if (queue == NULL || frame == NULL) {
        return false;
    }

    for (;;) {
        const uint32_t published =
            atomic_load_explicit(&queue->published, memory_order_acquire);
        uint32_t ticket = atomic_load_explicit(&queue->consumed, memory_order_relaxed);
        const uint32_t available = published - ticket;

        if (available == 0U) {
            return false;
        }
        if (available > CSI_FRAME_QUEUE_CAPACITY) {
            ticket = published - CSI_FRAME_QUEUE_CAPACITY;
            atomic_store_explicit(&queue->consumed, ticket, memory_order_relaxed);
        }

        csi_frame_queue_slot_t *slot = &queue->slots[ticket % CSI_FRAME_QUEUE_CAPACITY];
        unsigned int expected =
            csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_READY);
        if (!atomic_compare_exchange_strong_explicit(
                &slot->state,
                &expected,
                csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_READING),
                memory_order_seq_cst,
                memory_order_seq_cst)) {
            atomic_store_explicit(&queue->consumed, ticket + 1U, memory_order_release);
            continue;
        }

        sensing_csi_frame_t snapshot;
        unsigned char *snapshot_bytes = (unsigned char *)&snapshot;
        for (size_t word_index = 0; word_index < CSI_FRAME_QUEUE_FRAME_WORDS; word_index++) {
            const size_t offset = word_index * sizeof(unsigned int);
            const unsigned int word =
                atomic_load_explicit(&slot->frame_words[word_index], memory_order_relaxed);

            memcpy(snapshot_bytes + offset, &word, csi_frame_queue_word_size(offset));
        }

        expected = csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_READING);
        if (!atomic_compare_exchange_strong_explicit(
                &slot->state,
                &expected,
                csi_frame_queue_state(ticket, CSI_FRAME_QUEUE_STATE_CONSUMED),
                memory_order_seq_cst,
                memory_order_seq_cst)) {
            atomic_store_explicit(&queue->consumed, ticket + 1U, memory_order_release);
            continue;
        }

        *frame = snapshot;
        atomic_store_explicit(&queue->consumed, ticket + 1U, memory_order_release);
        return true;
    }
}

uint32_t csi_frame_queue_overflows(const csi_frame_queue_t *queue)
{
    if (queue == NULL) {
        return 0U;
    }

    return atomic_load_explicit(&queue->overflows, memory_order_relaxed);
}

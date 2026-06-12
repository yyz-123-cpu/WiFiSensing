#include "csi_receiver.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static sensing_csi_frame_t test_frame(uint32_t sequence)
{
    sensing_csi_frame_t frame = {0};

    frame.sequence = sequence;
    frame.timestamp_us = sequence * UINT32_C(1000);
    frame.rssi = (int8_t)(-30 - (int32_t)sequence);
    frame.noise_floor = -95;
    frame.csi_len = 4;
    frame.first_word_invalid = (sequence & UINT32_C(1)) != 0;
    frame.source_mac[0] = UINT8_C(0x10);
    frame.source_mac[5] = (uint8_t)sequence;
    frame.csi[0] = (int8_t)sequence;
    frame.csi[1] = (int8_t)(sequence + UINT32_C(1));
    frame.csi[2] = (int8_t)(sequence + UINT32_C(2));
    frame.csi[3] = (int8_t)(sequence + UINT32_C(3));
    return frame;
}

static void test_init_clears_queue_and_null_arguments_are_safe(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t frame = test_frame(1);

    memset(&queue, 0xa5, sizeof(queue));
    csi_frame_queue_init(&queue);

    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(&queue));
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &frame));

    csi_frame_queue_init(NULL);
    csi_frame_queue_push_drop_oldest(NULL, &frame);
    csi_frame_queue_push_drop_oldest(&queue, NULL);
    TEST_ASSERT_FALSE(csi_frame_queue_pop(NULL, &frame));
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, NULL));
    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(NULL));
    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(&queue));
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &frame));
}

static void test_fifo_without_overflow(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = {0};

    csi_frame_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(&queue));
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY; sequence++) {
        TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.sequence);
    }
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &popped));
}

static void test_overflow_drops_oldest_and_push_never_fails(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = {0};

    csi_frame_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY + 1U; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(1, csi_frame_queue_overflows(&queue));
    for (uint32_t sequence = 2; sequence <= CSI_FRAME_QUEUE_CAPACITY + 1U; sequence++) {
        TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.sequence);
    }
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &popped));
}

static void test_overflow_count_accumulates(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = {0};

    csi_frame_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY + 6U; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(6, csi_frame_queue_overflows(&queue));
    for (uint32_t sequence = 7; sequence <= CSI_FRAME_QUEUE_CAPACITY + 6U; sequence++) {
        TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.sequence);
    }
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &popped));
}

static void test_absorbs_sixteen_frame_scheduling_burst(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = {0};

    csi_frame_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= 16U; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(&queue));
    for (uint32_t sequence = 1; sequence <= 16U; sequence++) {
        TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.sequence);
    }
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &popped));
}

static void test_push_copies_complete_frame(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t source = test_frame(42);
    const sensing_csi_frame_t expected = source;
    sensing_csi_frame_t popped = {0};

    csi_frame_queue_init(&queue);
    csi_frame_queue_push_drop_oldest(&queue, &source);
    memset(&source, 0, sizeof(source));

    TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&expected, &popped, sizeof(expected)));
}

static void test_counters_wrap_using_unsigned_difference(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = {0};
    const uint32_t first_ticket = UINT32_MAX - UINT32_C(2);

    csi_frame_queue_init(&queue);
    atomic_store(&queue.published, first_ticket);
    atomic_store(&queue.consumed, first_ticket);

    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(0, csi_frame_queue_overflows(&queue));
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY; sequence++) {
        TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.sequence);
    }
    TEST_ASSERT_FALSE(csi_frame_queue_pop(&queue, &popped));
}

static void test_pop_does_not_spin_while_producer_reuses_oldest_slot(void)
{
    csi_frame_queue_t queue;
    sensing_csi_frame_t popped = test_frame(99);

    csi_frame_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= CSI_FRAME_QUEUE_CAPACITY; sequence++) {
        const sensing_csi_frame_t frame = test_frame(sequence);
        csi_frame_queue_push_drop_oldest(&queue, &frame);
    }

    atomic_store(&queue.slots[0].state, CSI_FRAME_QUEUE_CAPACITY << 2U);

    TEST_ASSERT_TRUE(csi_frame_queue_pop(&queue, &popped));
    TEST_ASSERT_EQUAL_INT(2, popped.sequence);
}

int main(void)
{
    test_init_clears_queue_and_null_arguments_are_safe();
    test_fifo_without_overflow();
    test_overflow_drops_oldest_and_push_never_fails();
    test_overflow_count_accumulates();
    test_absorbs_sixteen_frame_scheduling_burst();
    test_push_copies_complete_frame();
    test_counters_wrap_using_unsigned_difference();
    test_pop_does_not_spin_while_producer_reuses_oldest_slot();

    return test_finish();
}

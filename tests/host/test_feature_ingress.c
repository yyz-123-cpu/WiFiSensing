#include "feature_ingress.h"
#include "test_common.h"

#include <stdint.h>
#include <string.h>

static feature_ingress_frame_t test_frame(uint32_t sequence)
{
    feature_ingress_frame_t frame = {0};

    frame.source_mac[0] = UINT8_C(0x10);
    frame.source_mac[5] = (uint8_t)sequence;
    frame.length = 4U;
    frame.payload[0] = (uint8_t)sequence;
    frame.payload[1] = (uint8_t)(sequence + UINT32_C(1));
    frame.payload[2] = (uint8_t)(sequence + UINT32_C(2));
    frame.payload[3] = (uint8_t)(sequence + UINT32_C(3));
    frame.received_ms = sequence * UINT32_C(100);
    return frame;
}

static void test_init_clears_queue_and_null_arguments_are_safe(void)
{
    feature_ingress_queue_t queue;
    feature_ingress_frame_t frame = test_frame(1);

    memset(&queue, 0xa5, sizeof(queue));
    feature_ingress_queue_init(&queue);

    TEST_ASSERT_EQUAL_INT(0, feature_ingress_queue_overflows(&queue));
    TEST_ASSERT_FALSE(feature_ingress_queue_pop(&queue, &frame));
    feature_ingress_queue_init(NULL);
    feature_ingress_queue_push_drop_oldest(NULL, &frame);
    feature_ingress_queue_push_drop_oldest(&queue, NULL);
    TEST_ASSERT_FALSE(feature_ingress_queue_pop(NULL, &frame));
    TEST_ASSERT_FALSE(feature_ingress_queue_pop(&queue, NULL));
    TEST_ASSERT_EQUAL_INT(0, feature_ingress_queue_overflows(NULL));
}

static void test_fifo_and_complete_frame_copy(void)
{
    feature_ingress_queue_t queue;
    feature_ingress_frame_t source = test_frame(42);
    const feature_ingress_frame_t expected = source;
    feature_ingress_frame_t popped = {0};

    feature_ingress_queue_init(&queue);
    feature_ingress_queue_push_drop_oldest(&queue, &source);
    memset(&source, 0, sizeof(source));

    TEST_ASSERT_TRUE(feature_ingress_queue_pop(&queue, &popped));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&expected, &popped, sizeof(expected)));
    TEST_ASSERT_FALSE(feature_ingress_queue_pop(&queue, &popped));
}

static void test_absorbs_sixteen_packet_burst(void)
{
    feature_ingress_queue_t queue;
    feature_ingress_frame_t popped = {0};

    feature_ingress_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY; sequence++) {
        const feature_ingress_frame_t frame = test_frame(sequence);
        feature_ingress_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(0, feature_ingress_queue_overflows(&queue));
    for (uint32_t sequence = 1; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY; sequence++) {
        TEST_ASSERT_TRUE(feature_ingress_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.payload[0]);
    }
}

static void test_overflow_drops_oldest_and_accumulates(void)
{
    feature_ingress_queue_t queue;
    feature_ingress_frame_t popped = {0};

    feature_ingress_queue_init(&queue);
    for (uint32_t sequence = 1; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY + 6U; sequence++) {
        const feature_ingress_frame_t frame = test_frame(sequence);
        feature_ingress_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(6, feature_ingress_queue_overflows(&queue));
    for (uint32_t sequence = 7; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY + 6U; sequence++) {
        TEST_ASSERT_TRUE(feature_ingress_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.payload[0]);
    }
    TEST_ASSERT_FALSE(feature_ingress_queue_pop(&queue, &popped));
}

static void test_counter_wrap_uses_unsigned_difference(void)
{
    feature_ingress_queue_t queue;
    feature_ingress_frame_t popped = {0};
    const uint32_t first_ticket = UINT32_MAX - UINT32_C(2);

    feature_ingress_queue_init(&queue);
    atomic_store(&queue.published, first_ticket);
    atomic_store(&queue.consumed, first_ticket);
    for (uint32_t sequence = 1; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY; sequence++) {
        const feature_ingress_frame_t frame = test_frame(sequence);
        feature_ingress_queue_push_drop_oldest(&queue, &frame);
    }

    TEST_ASSERT_EQUAL_INT(0, feature_ingress_queue_overflows(&queue));
    for (uint32_t sequence = 1; sequence <= FEATURE_INGRESS_QUEUE_CAPACITY; sequence++) {
        TEST_ASSERT_TRUE(feature_ingress_queue_pop(&queue, &popped));
        TEST_ASSERT_EQUAL_INT(sequence, popped.payload[0]);
    }
}

int main(void)
{
    test_init_clears_queue_and_null_arguments_are_safe();
    test_fifo_and_complete_frame_copy();
    test_absorbs_sixteen_packet_burst();
    test_overflow_drops_oldest_and_accumulates();
    test_counter_wrap_uses_unsigned_difference();

    return test_finish();
}

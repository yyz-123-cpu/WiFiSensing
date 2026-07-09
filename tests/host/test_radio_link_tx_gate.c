#include "radio_link_tx_gate.h"
#include "test_common.h"

#include <stdint.h>

static void test_first_packet_starts_in_flight_window(void)
{
    radio_link_tx_gate_t gate;

    radio_link_tx_gate_init(&gate, UINT64_C(25000));

    TEST_ASSERT_TRUE(radio_link_tx_gate_begin(&gate, UINT64_C(1000)));
    TEST_ASSERT_TRUE(radio_link_tx_gate_in_flight(&gate));
}

static void test_blocks_until_send_callback_completes(void)
{
    radio_link_tx_gate_t gate;

    radio_link_tx_gate_init(&gate, UINT64_C(25000));

    TEST_ASSERT_TRUE(radio_link_tx_gate_begin(&gate, UINT64_C(1000)));
    TEST_ASSERT_FALSE(radio_link_tx_gate_begin(&gate, UINT64_C(11000)));

    radio_link_tx_gate_complete(&gate);

    TEST_ASSERT_FALSE(radio_link_tx_gate_in_flight(&gate));
    TEST_ASSERT_TRUE(radio_link_tx_gate_begin(&gate, UINT64_C(12000)));
}

static void test_timeout_recovers_missing_callback(void)
{
    radio_link_tx_gate_t gate;

    radio_link_tx_gate_init(&gate, UINT64_C(25000));

    TEST_ASSERT_TRUE(radio_link_tx_gate_begin(&gate, UINT64_C(1000)));
    TEST_ASSERT_FALSE(radio_link_tx_gate_begin(&gate, UINT64_C(25000)));
    TEST_ASSERT_TRUE(radio_link_tx_gate_begin(&gate, UINT64_C(26000)));
    TEST_ASSERT_TRUE(radio_link_tx_gate_in_flight(&gate));
}

static void test_null_arguments_are_safe(void)
{
    radio_link_tx_gate_init(NULL, UINT64_C(25000));
    radio_link_tx_gate_complete(NULL);
    TEST_ASSERT_FALSE(radio_link_tx_gate_begin(NULL, UINT64_C(0)));
    TEST_ASSERT_FALSE(radio_link_tx_gate_in_flight(NULL));
}

int main(void)
{
    test_first_packet_starts_in_flight_window();
    test_blocks_until_send_callback_completes();
    test_timeout_recovers_missing_callback();
    test_null_arguments_are_safe();

    return test_finish();
}

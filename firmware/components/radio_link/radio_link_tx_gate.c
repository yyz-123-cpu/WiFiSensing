#include "radio_link_tx_gate.h"

#include <stddef.h>

void radio_link_tx_gate_init(radio_link_tx_gate_t *gate, uint32_t timeout_us)
{
    if (gate == NULL) {
        return;
    }

    atomic_store(&gate->in_flight, 0U);
    atomic_store(&gate->started_us, 0U);
    gate->timeout_us = timeout_us == 0U ? 1U : timeout_us;
}

bool radio_link_tx_gate_begin(radio_link_tx_gate_t *gate, uint32_t now_us)
{
    if (gate == NULL) {
        return false;
    }

    if (atomic_load(&gate->in_flight) == 0U) {
        atomic_store(&gate->started_us, now_us);
        atomic_store(&gate->in_flight, 1U);
        return true;
    }

    const uint32_t started_us = (uint32_t)atomic_load(&gate->started_us);
    if ((uint32_t)(now_us - started_us) < gate->timeout_us) {
        return false;
    }

    atomic_store(&gate->started_us, now_us);
    atomic_store(&gate->in_flight, 1U);
    return true;
}

void radio_link_tx_gate_complete(radio_link_tx_gate_t *gate)
{
    if (gate == NULL) {
        return;
    }

    atomic_store(&gate->in_flight, 0U);
}

bool radio_link_tx_gate_in_flight(const radio_link_tx_gate_t *gate)
{
    return gate != NULL && atomic_load(&gate->in_flight) != 0U;
}

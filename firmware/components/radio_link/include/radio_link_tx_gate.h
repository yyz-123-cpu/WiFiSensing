#ifndef RADIO_LINK_TX_GATE_H
#define RADIO_LINK_TX_GATE_H

#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

typedef struct {
    atomic_uint in_flight;
    atomic_uint started_us;
    uint32_t timeout_us;
} radio_link_tx_gate_t;

void radio_link_tx_gate_init(radio_link_tx_gate_t *gate, uint32_t timeout_us);
bool radio_link_tx_gate_begin(radio_link_tx_gate_t *gate, uint32_t now_us);
void radio_link_tx_gate_complete(radio_link_tx_gate_t *gate);
bool radio_link_tx_gate_in_flight(const radio_link_tx_gate_t *gate);

#endif

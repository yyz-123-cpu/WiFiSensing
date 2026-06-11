#ifndef RADIO_LINK_H
#define RADIO_LINK_H

#include "esp_err.h"

#include <stddef.h>
#include <stdint.h>

#define RADIO_LINK_MAC_LENGTH 6U

typedef enum {
    RADIO_LINK_ROLE_COORDINATOR = 0,
    RADIO_LINK_ROLE_RECEIVER
} radio_link_role_t;

esp_err_t radio_link_init(radio_link_role_t role,
                          uint8_t channel,
                          const char *coordinator_mac);
esp_err_t radio_link_get_coordinator_mac(uint8_t mac[RADIO_LINK_MAC_LENGTH]);
esp_err_t radio_link_send_broadcast(const void *data, size_t length);
esp_err_t radio_link_send_coordinator(const void *data, size_t length);

#endif

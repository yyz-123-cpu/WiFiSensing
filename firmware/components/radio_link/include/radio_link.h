#ifndef RADIO_LINK_H
#define RADIO_LINK_H

#include "esp_err.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RADIO_LINK_MAC_LENGTH 6U

typedef enum {
    RADIO_LINK_ROLE_COORDINATOR = 0,
    RADIO_LINK_ROLE_RECEIVER
} radio_link_role_t;

typedef void (*radio_link_receive_callback_t)(const uint8_t source_mac[RADIO_LINK_MAC_LENGTH],
                                              const uint8_t *data,
                                              size_t length,
                                              void *context);

bool radio_link_parse_unicast_mac(const char *text,
                                  uint8_t mac[RADIO_LINK_MAC_LENGTH]);
esp_err_t radio_link_init(radio_link_role_t role,
                          uint8_t channel,
                          const char *coordinator_mac);
esp_err_t radio_link_register_receive_callback(radio_link_receive_callback_t callback,
                                               void *context);
esp_err_t radio_link_get_coordinator_mac(uint8_t mac[RADIO_LINK_MAC_LENGTH]);
esp_err_t radio_link_send_broadcast(const void *data, size_t length);
esp_err_t radio_link_send_coordinator(const void *data, size_t length);

#endif

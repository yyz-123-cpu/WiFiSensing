#include "radio_link.h"
#include "radio_link_tx_gate.h"

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "nvs_flash.h"

#include <stdbool.h>
#include <string.h>

typedef struct {
    radio_link_role_t role;
    uint8_t coordinator_mac[RADIO_LINK_MAC_LENGTH];
    uint8_t peer_mac[RADIO_LINK_MAC_LENGTH];
    esp_netif_t *station_netif;
    radio_link_tx_gate_t tx_gate;
    bool initialized;
    bool nvs_initialized;
    bool event_loop_created;
    bool wifi_initialized;
    bool wifi_started;
    bool esp_now_initialized;
    bool peer_added;
    bool send_callback_registered;
    bool receive_callback_registered;
    radio_link_receive_callback_t receive_callback;
    void *receive_context;
} radio_link_context_t;

#define RADIO_LINK_SEND_TIMEOUT_US UINT32_C(25000)

static const uint8_t radio_link_broadcast_mac[RADIO_LINK_MAC_LENGTH] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};
static radio_link_context_t radio_link_context;

static int radio_link_hex_value(char value)
{
    if (value >= '0' && value <= '9') {
        return value - '0';
    }
    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }
    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }
    return -1;
}

bool radio_link_parse_unicast_mac(const char *text,
                                  uint8_t mac[RADIO_LINK_MAC_LENGTH])
{
    bool any_nonzero = false;

    if (text == NULL || mac == NULL || strlen(text) != 17U) {
        return false;
    }

    for (size_t index = 0; index < RADIO_LINK_MAC_LENGTH; index++) {
        const size_t offset = index * 3U;
        const int high = radio_link_hex_value(text[offset]);
        const int low = radio_link_hex_value(text[offset + 1U]);

        if (high < 0 || low < 0 ||
            (index + 1U < RADIO_LINK_MAC_LENGTH && text[offset + 2U] != ':')) {
            return false;
        }
        mac[index] = (uint8_t)((high << 4) | low);
        any_nonzero = any_nonzero || mac[index] != 0U;
    }

    return any_nonzero && (mac[0] & UINT8_C(1)) == 0U;
}

static void radio_link_cleanup(void)
{
    if (radio_link_context.receive_callback_registered) {
        (void)esp_now_unregister_recv_cb();
    }
    if (radio_link_context.send_callback_registered) {
        (void)esp_now_unregister_send_cb();
    }
    if (radio_link_context.peer_added) {
        (void)esp_now_del_peer(radio_link_context.peer_mac);
    }
    if (radio_link_context.esp_now_initialized) {
        (void)esp_now_deinit();
    }
    if (radio_link_context.wifi_started) {
        (void)esp_wifi_stop();
    }
    if (radio_link_context.wifi_initialized) {
        (void)esp_wifi_deinit();
    }
    if (radio_link_context.station_netif != NULL) {
        esp_netif_destroy_default_wifi(radio_link_context.station_netif);
    }
    if (radio_link_context.event_loop_created) {
        (void)esp_event_loop_delete_default();
    }
    if (radio_link_context.nvs_initialized) {
        (void)nvs_flash_deinit();
    }
    memset(&radio_link_context, 0, sizeof(radio_link_context));
}

static esp_err_t radio_link_init_nvs(void)
{
    esp_err_t result = nvs_flash_init();

    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        result = nvs_flash_erase();
        if (result == ESP_OK) {
            result = nvs_flash_init();
        }
    }
    return result;
}

static esp_err_t radio_link_add_role_peer(uint8_t channel)
{
    esp_now_peer_info_t peer = {
        .channel = channel,
        .ifidx = WIFI_IF_STA,
        .encrypt = false,
    };
    esp_now_rate_config_t rate_config = {
        .phymode = WIFI_PHY_MODE_HT20,
        .rate = WIFI_PHY_RATE_MCS0_LGI,
        .ersu = false,
        .dcm = false,
    };
    const uint8_t *peer_mac =
        radio_link_context.role == RADIO_LINK_ROLE_COORDINATOR
            ? radio_link_broadcast_mac
            : radio_link_context.coordinator_mac;

    memcpy(peer.peer_addr, peer_mac, RADIO_LINK_MAC_LENGTH);
    memcpy(radio_link_context.peer_mac, peer_mac, RADIO_LINK_MAC_LENGTH);
    esp_err_t result = esp_now_add_peer(&peer);
    if (result != ESP_OK) {
        return result;
    }

    radio_link_context.peer_added = true;
    return esp_now_set_peer_rate_config(peer.peer_addr, &rate_config);
}

static void radio_link_receive_bridge(const esp_now_recv_info_t *info,
                                      const uint8_t *data,
                                      int data_length)
{
    if (radio_link_context.receive_callback == NULL || info == NULL ||
        info->src_addr == NULL || data == NULL || data_length <= 0) {
        return;
    }

    radio_link_context.receive_callback(info->src_addr,
                                        data,
                                        (size_t)data_length,
                                        radio_link_context.receive_context);
}

static void radio_link_send_bridge(const esp_now_send_info_t *tx_info,
                                   esp_now_send_status_t status)
{
    (void)tx_info;
    (void)status;

    radio_link_tx_gate_complete(&radio_link_context.tx_gate);
}

esp_err_t radio_link_init(radio_link_role_t role,
                          uint8_t channel,
                          const char *coordinator_mac)
{
    esp_err_t result;

    if (radio_link_context.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if ((role != RADIO_LINK_ROLE_COORDINATOR && role != RADIO_LINK_ROLE_RECEIVER) ||
        channel == 0U || channel > 11U ||
        !radio_link_parse_unicast_mac(coordinator_mac,
                                      radio_link_context.coordinator_mac)) {
        memset(&radio_link_context, 0, sizeof(radio_link_context));
        return ESP_ERR_INVALID_ARG;
    }
    radio_link_context.role = role;
    radio_link_tx_gate_init(&radio_link_context.tx_gate,
                            RADIO_LINK_SEND_TIMEOUT_US);

    result = radio_link_init_nvs();
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.nvs_initialized = true;

    result = esp_netif_init();
    if (result != ESP_OK) {
        goto fail;
    }
    result = esp_event_loop_create_default();
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.event_loop_created = true;

    radio_link_context.station_netif = esp_netif_create_default_wifi_sta();
    if (radio_link_context.station_netif == NULL) {
        result = ESP_ERR_NO_MEM;
        goto fail;
    }

    const wifi_init_config_t wifi_config = WIFI_INIT_CONFIG_DEFAULT();
    result = esp_wifi_init(&wifi_config);
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.wifi_initialized = true;

    result = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (result != ESP_OK) {
        goto fail;
    }
    result = esp_wifi_set_mode(WIFI_MODE_STA);
    if (result != ESP_OK) {
        goto fail;
    }
    if (role == RADIO_LINK_ROLE_COORDINATOR) {
        result = esp_wifi_set_mac(WIFI_IF_STA, radio_link_context.coordinator_mac);
        if (result != ESP_OK) {
            goto fail;
        }
    }
    result = esp_wifi_start();
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.wifi_started = true;

    result = esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);
    if (result != ESP_OK) {
        goto fail;
    }
    result = esp_wifi_set_ps(WIFI_PS_NONE);
    if (result != ESP_OK) {
        goto fail;
    }
    result = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
    if (result != ESP_OK) {
        goto fail;
    }

    result = esp_now_init();
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.esp_now_initialized = true;

    result = esp_now_register_send_cb(radio_link_send_bridge);
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.send_callback_registered = true;

    result = radio_link_add_role_peer(channel);
    if (result != ESP_OK) {
        goto fail;
    }
    radio_link_context.initialized = true;
    return ESP_OK;

fail:
    radio_link_cleanup();
    return result;
}

static esp_err_t radio_link_send_peer(const uint8_t peer_mac[RADIO_LINK_MAC_LENGTH],
                                      const void *data,
                                      size_t length)
{
    const uint32_t now_us = (uint32_t)esp_timer_get_time();

    if (!radio_link_tx_gate_begin(&radio_link_context.tx_gate, now_us)) {
        return ESP_ERR_TIMEOUT;
    }

    const esp_err_t result = esp_now_send(peer_mac, data, length);
    if (result != ESP_OK) {
        radio_link_tx_gate_complete(&radio_link_context.tx_gate);
    }
    return result;
}

esp_err_t radio_link_register_receive_callback(radio_link_receive_callback_t callback,
                                               void *context)
{
    if (callback == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_link_context.initialized ||
        radio_link_context.role != RADIO_LINK_ROLE_COORDINATOR ||
        radio_link_context.receive_callback_registered) {
        return ESP_ERR_INVALID_STATE;
    }

    radio_link_context.receive_callback = callback;
    radio_link_context.receive_context = context;
    const esp_err_t result = esp_now_register_recv_cb(radio_link_receive_bridge);
    if (result != ESP_OK) {
        radio_link_context.receive_callback = NULL;
        radio_link_context.receive_context = NULL;
        return result;
    }
    radio_link_context.receive_callback_registered = true;
    return ESP_OK;
}

esp_err_t radio_link_get_coordinator_mac(uint8_t mac[RADIO_LINK_MAC_LENGTH])
{
    if (mac == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_link_context.initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    memcpy(mac, radio_link_context.coordinator_mac, RADIO_LINK_MAC_LENGTH);
    return ESP_OK;
}

esp_err_t radio_link_send_broadcast(const void *data, size_t length)
{
    if (data == NULL || length == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_link_context.initialized ||
        radio_link_context.role != RADIO_LINK_ROLE_COORDINATOR) {
        return ESP_ERR_INVALID_STATE;
    }

    return radio_link_send_peer(radio_link_broadcast_mac, data, length);
}

esp_err_t radio_link_send_coordinator(const void *data, size_t length)
{
    if (data == NULL || length == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!radio_link_context.initialized ||
        radio_link_context.role != RADIO_LINK_ROLE_RECEIVER) {
        return ESP_ERR_INVALID_STATE;
    }

    return radio_link_send_peer(radio_link_context.coordinator_mac, data, length);
}

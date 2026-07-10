idf_component_register(
    SRCS "radio_link.c" "radio_link_tx_gate.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_event esp_netif esp_timer esp_wifi nvs_flash
)

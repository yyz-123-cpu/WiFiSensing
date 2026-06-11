idf_component_register(
    SRCS "app_main.c"
    REQUIRES csi_receiver esp_wifi feature_protocol radio_link sensing_core
)

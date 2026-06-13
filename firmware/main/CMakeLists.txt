idf_component_register(
    SRCS "app_main.c"
    REQUIRES csi_receiver esp_wifi event_episode fall_detector feature_ingress
             feature_protocol fusion_core radio_link sensing_core
)

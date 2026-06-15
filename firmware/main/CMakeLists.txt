idf_component_register(
    SRCS "app_main.c"
    REQUIRES csi_receiver esp_wifi event_episode event_outcome fall_detector
             feature_ingress feature_protocol fusion_core local_change radio_link
             sensing_core
)

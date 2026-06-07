idf_component_register(
    SRCS "csi_frame_queue.c" "csi_receiver_idf.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi sensing_core
)

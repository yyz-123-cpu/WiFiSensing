cmake_minimum_required(VERSION 3.16)

project(sensing_core_host_tests C)

enable_testing()

add_executable(test_sensing_core
    test_sensing_core.c
    ../../firmware/components/sensing_core/sensing_core.c
)

target_include_directories(test_sensing_core PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/sensing_core/include"
)

target_link_libraries(test_sensing_core PRIVATE m)

add_test(NAME sensing_core_smoke COMMAND test_sensing_core)

add_executable(test_feature_protocol
    test_feature_protocol.c
    ../../firmware/components/feature_protocol/feature_protocol.c
)

target_include_directories(test_feature_protocol PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/feature_protocol/include"
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/sensing_core/include"
)

target_link_libraries(test_feature_protocol PRIVATE m)

add_test(NAME feature_protocol COMMAND test_feature_protocol)

add_executable(test_csi_receiver
    test_csi_receiver.c
    ../../firmware/components/csi_receiver/csi_frame_queue.c
)

target_include_directories(test_csi_receiver PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/csi_receiver/include"
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/sensing_core/include"
)

add_test(NAME csi_receiver COMMAND test_csi_receiver)

add_executable(test_fusion_core
    test_fusion_core.c
    ../../firmware/components/fusion_core/fusion_core.c
)

target_include_directories(test_fusion_core PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/fusion_core/include"
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/sensing_core/include"
)

target_link_libraries(test_fusion_core PRIVATE m)

add_test(NAME fusion_core COMMAND test_fusion_core)

add_executable(test_feature_ingress
    test_feature_ingress.c
    ../../firmware/components/feature_ingress/feature_ingress.c
)

target_include_directories(test_feature_ingress PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/feature_ingress/include"
)

add_test(NAME feature_ingress COMMAND test_feature_ingress)

add_executable(test_radio_link_tx_gate
    test_radio_link_tx_gate.c
    ../../firmware/components/radio_link/radio_link_tx_gate.c
)

target_include_directories(test_radio_link_tx_gate PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/radio_link/include"
)

add_test(NAME radio_link_tx_gate COMMAND test_radio_link_tx_gate)

add_executable(test_fall_detector
    test_fall_detector.c
    ../../firmware/components/fall_detector/fall_detector.c
)

target_include_directories(test_fall_detector PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/fall_detector/include"
)

add_test(NAME fall_detector COMMAND test_fall_detector)

add_executable(test_event_episode
    test_event_episode.c
    ../../firmware/components/event_episode/event_episode.c
)

target_include_directories(test_event_episode PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/event_episode/include"
)

target_link_libraries(test_event_episode PRIVATE m)

add_test(NAME event_episode COMMAND test_event_episode)

add_executable(test_event_outcome
    test_event_outcome.c
    ../../firmware/components/event_outcome/event_outcome.c
)

target_include_directories(test_event_outcome PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/event_outcome/include"
)

target_link_libraries(test_event_outcome PRIVATE m)

add_test(NAME event_outcome COMMAND test_event_outcome)

add_executable(test_local_change
    test_local_change.c
    ../../firmware/components/local_change/local_change.c
)

target_include_directories(test_local_change PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../../firmware/components/local_change/include"
)

target_link_libraries(test_local_change PRIVATE m)

add_test(NAME local_change COMMAND test_local_change)

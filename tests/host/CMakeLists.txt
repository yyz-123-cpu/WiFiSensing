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

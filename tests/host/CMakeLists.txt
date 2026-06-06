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

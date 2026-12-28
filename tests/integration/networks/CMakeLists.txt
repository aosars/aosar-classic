# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# One CanIf, one host driver and the same frame IDs in both partitions.
aosar_add_config_headers(network_headers)
target_include_directories(network_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/config"
)
aosar_add_comm(network_canif CanIf network_headers)
set(host "${PROJECT_SOURCE_DIR}/adapters/host")
target_sources(network_canif PRIVATE
    "${host}/host_can_tx.c" "${host}/host_can_complete.c"
)

foreach(layout IN ITEMS separate grouped)
    set(sm network_${layout}_sm)
    aosar_add_comm(${sm} CanSM network_headers)
    if(layout STREQUAL "grouped")
        target_compile_definitions(${sm} PUBLIC TEST_GROUPED)
    endif()
    foreach(id IN ITEMS 9 1 255)
        set(test test_can_${layout})
        set(name can_${layout})
        if(NOT id EQUAL 9)
            string(APPEND test _${id})
            string(APPEND name _${id})
        endif()
        add_host_test(${test} ${name} test_networks.c
            ${sm} network_canif aosar_comm_headers aosar_comm_layouts
            aosar_host_det unity
        )
        target_sources(${test} PRIVATE network_tables.c)
        target_compile_definitions(${test} PRIVATE TEST_SECOND_ID=${id}u)
        set_property(TARGET ${test} PROPERTY C_STANDARD 11)
    endforeach()
endforeach()
add_stop_test(canif test_can_separate can_networks)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

set(stack "${PROJECT_SOURCE_DIR}/bsw/communication")
set(host "${PROJECT_SOURCE_DIR}/adapters/host")
set(cantp_sources
    "${stack}/CanTp/src/CanTp.c"
    "${stack}/CanTp/src/CanTp_Main.c"
    "${stack}/CanTp/src/CanTp_Rx.c"
    "${stack}/CanTp/src/CanTp_Tx.c"
)
# Use identical lower layers for the controlled peer and the Com ECU.
function(add_frame_stack target headers routes capacity)
    aosar_add_config_headers(${headers})
    target_include_directories(${headers} INTERFACE
        ${ARGN} "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_compile_definitions(${headers} INTERFACE
        AOSAR_CANTP_TABLES
        CANTP_RX_NSDU_COUNT=${capacity} CANTP_TX_NSDU_COUNT=${capacity}
        PDUR_TP_RX_ROUTE_COUNT=${routes} PDUR_TP_TX_ROUTE_COUNT=${routes}
        LSDUR_TP_RX_ROUTE_COUNT=${routes} LSDUR_TP_TX_ROUTE_COUNT=${routes}
        LSDUR_META_DATA_SUPPORT=STD_ON PDUR_META_DATA_SUPPORT=STD_ON
    )
    add_library(${target} STATIC
        "${host}/host_can_tx.c" "${host}/host_can_complete.c"
    )
    foreach(module IN ITEMS CanIf LSduR PduR)
        target_sources(${target} PRIVATE
            "${stack}/${module}/src/${module}.c"
            "${stack}/${module}/src/${module}_Tx.c"
        )
    endforeach()
    aosar_configure_c11(${target})
    target_link_libraries(${target} PUBLIC ${headers} aosar_comm_headers
        aosar_comm_layouts AOSAR::SchM AOSAR::Det PRIVATE aosar_memmap
    )
endfunction()

add_frame_stack(frame_stack frame_headers 2u 4u)
target_sources(frame_stack PRIVATE ${cantp_sources})
add_frame_stack(tp_stack stack_headers 5u 5u
    "${CMAKE_CURRENT_SOURCE_DIR}/stack"
)
aosar_add_comm(stack_com Com stack_headers)

# Keep the test binaries in the directory collected by host-coverage.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/tests")
add_host_test(test_cantp_frames cantp_frames test_frames.c
    frame_stack aosar_host_det unity
)
target_include_directories(test_cantp_frames PRIVATE ../../../config)
add_stop_test(cantp test_cantp_frames cantp_frames)
foreach(event IN ITEMS cts cf restart)
    add_test(NAME cantp_rx_expiry_${event}
        COMMAND test_cantp_frames expiry ${event}
    )
endforeach()

# Both CanTp builds drive the same Com and lower layers.
foreach(profile IN ITEMS stack queued)
    set(transport cantp_${profile}_transport)
    add_library(${transport} STATIC ${cantp_sources})
    aosar_configure_c11(${transport})
    target_link_libraries(${transport} PUBLIC tp_stack PRIVATE aosar_memmap)
    if(profile STREQUAL "queued")
        target_compile_definitions(${transport} PUBLIC
            CANTP_PENDING_TX_NSDU_SUPPORT=STD_ON
        )
    endif()
    add_host_test(test_cantp_${profile} cantp_${profile} stack/test_stack.c
        stack_com ${transport} test_schm_binding aosar_host_det
        test_cantp_check unity
    )
    target_sources(test_cantp_${profile} PRIVATE stack/ecu.c)
endforeach()

# Controlled confirmations, copy budgets and sparse N-SDU handles.
add_executable(test_cantp_pending test_pending.c ${cantp_sources})
aosar_configure_c11(test_cantp_pending)
target_compile_definitions(test_cantp_pending PRIVATE
    AOSAR_CANTP_TABLES CANTP_PENDING_TX_NSDU_SUPPORT=STD_ON
    PDUR_TP_TX_ROUTE_COUNT=5u PDUR_TP_RX_ROUTE_COUNT=1u
    LSDUR_TP_TX_ROUTE_COUNT=2u LSDUR_TP_RX_ROUTE_COUNT=6u
)
target_link_libraries(test_cantp_pending PRIVATE
    AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
    AOSAR::SchM aosar_memmap aosar_host_det unity
)
add_test(NAME cantp_pending COMMAND test_cantp_pending)
add_stop_test(cantp test_cantp_pending cantp_pending)

# Exercise sparse read-only defaults without linking the writable instance.
add_executable(test_cantp_read_only ../../unit/CanTp/test_lifecycle.c
    "${stack}/CanTp/src/CanTp.c" "${stack}/CanTp/src/CanTp_Main.c"
)
aosar_configure_c11(test_cantp_read_only)
target_include_directories(test_cantp_read_only PRIVATE "${stack}/CanTp/src")
target_compile_options(test_cantp_read_only PRIVATE
    -UCANTP_CHANGE_PARAMETER_API -DCANTP_CHANGE_PARAMETER_API=STD_OFF
    -UCANTP_READ_PARAMETER_API -DCANTP_READ_PARAMETER_API=STD_ON
)
target_link_libraries(test_cantp_read_only PRIVATE
    AOSAR::ConfigHeaders aosar_comm_layouts AOSAR::SchM aosar_memmap
    test_cantp_check aosar_host_det unity
)
add_test(NAME cantp_read_only COMMAND test_cantp_read_only)

# Check the very same tables that run the loopback.
add_executable(test_cantp_layout ../../../config/check_config.c
    stack/ecu.c ../../../config/host/src/CanSM_Cfg.c
)
aosar_configure_c11(test_cantp_layout)
target_link_libraries(test_cantp_layout PRIVATE
    stack_headers aosar_comm_headers aosar_comm_layouts test_cantp_check
)
add_test(NAME cantp_layout COMMAND test_cantp_layout)

# A physical data connection can require a reverse frame even when the
# upper layer has no SDUs in that direction. Link both frame callbacks.
foreach(direction IN ITEMS RX TX)
    string(TOLOWER "${direction}" name)
    set(target test_cantp_${name}_only)
    add_executable(${target} ../../unit/CanTp/test_endpoints.c ${cantp_sources})
    aosar_configure_c11(${target})
    target_compile_definitions(${target} PRIVATE
        AOSAR_CANTP_TABLES PDUR_TP_${direction}_ROUTE_COUNT=1u
        LSDUR_TP_RX_ROUTE_COUNT=1u LSDUR_TP_TX_ROUTE_COUNT=1u
    )
    target_link_libraries(${target} PRIVATE
        AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
        AOSAR::SchM aosar_memmap aosar_host_det unity
    )
    add_test(NAME cantp_${name}_only COMMAND ${target})
endforeach()

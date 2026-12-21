# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Pair the production transport stack and mailbox with a controllable Com peer.
aosar_add_config_headers(frame_headers)
target_include_directories(frame_headers INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)
target_compile_definitions(frame_headers INTERFACE
    AOSAR_CANTP_TABLES
    CANTP_RX_NSDU_COUNT=4u CANTP_TX_NSDU_COUNT=4u
    PDUR_TP_RX_ROUTE_COUNT=2u PDUR_TP_TX_ROUTE_COUNT=2u
    LSDUR_TP_RX_ROUTE_COUNT=2u LSDUR_TP_TX_ROUTE_COUNT=2u
    LSDUR_META_DATA_SUPPORT=STD_ON PDUR_META_DATA_SUPPORT=STD_ON
)
set(stack "${PROJECT_SOURCE_DIR}/bsw/communication")
set(host "${PROJECT_SOURCE_DIR}/adapters/host")
set(cantp_sources
    "${stack}/CanTp/src/CanTp.c"
    "${stack}/CanTp/src/CanTp_Main.c"
    "${stack}/CanTp/src/CanTp_Rx.c"
    "${stack}/CanTp/src/CanTp_Tx.c"
)
add_library(frame_stack STATIC ${cantp_sources}
    "${host}/host_can_tx.c" "${host}/host_can_complete.c"
)
foreach(module IN ITEMS CanIf LSduR PduR)
    target_sources(frame_stack PRIVATE
        "${stack}/${module}/src/${module}.c"
        "${stack}/${module}/src/${module}_Tx.c"
    )
endforeach()
aosar_configure_c11(frame_stack)
target_link_libraries(frame_stack PUBLIC frame_headers aosar_comm_headers
    aosar_comm_layouts AOSAR::SchM AOSAR::Det PRIVATE aosar_memmap
)
# Keep the test binaries in the directory collected by host-coverage.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/tests")
add_host_test(test_cantp_frames cantp_frames test_frames.c
    frame_stack aosar_host_det unity
)
target_include_directories(test_cantp_frames PRIVATE ../../../config)
add_stop_test(cantp test_cantp_frames cantp_frames)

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

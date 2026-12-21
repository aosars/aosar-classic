# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_cantp_headers INTERFACE)
add_library(AOSAR::CanTpHeaders ALIAS aosar_cantp_headers)
target_link_libraries(aosar_cantp_headers INTERFACE AOSAR::ConfigHeaders)
target_sources(aosar_cantp_headers INTERFACE
    FILE_SET HEADERS BASE_DIRS include FILES include/CanTp.h
)
# Test variants supply their own configuration switches.
target_include_directories(aosar_comm_layouts INTERFACE config include)

aosar_add_comm(aosar_cantp CanTp AOSAR::ConfigHeaders)
add_library(AOSAR::CanTp ALIAS aosar_cantp)
target_sources(aosar_cantp PRIVATE src/CanTp_Main.c)
if(CanTp IN_LIST aosar_table_modules)
    target_sources(aosar_cantp PRIVATE src/CanTp_Rx.c src/CanTp_Tx.c)
    # Transport runtime reports remain enabled with DET checks off.
    target_link_libraries(aosar_cantp PRIVATE AOSAR::Det)
endif()
target_include_directories(aosar_cantp PRIVATE config)
target_link_libraries(aosar_cantp PUBLIC AOSAR::SchM)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_cantp_headers INTERFACE)
add_library(AOSAR::CanTpHeaders ALIAS aosar_cantp_headers)
target_link_libraries(aosar_cantp_headers INTERFACE AOSAR::Types)
target_sources(aosar_cantp_headers INTERFACE
    FILE_SET HEADERS BASE_DIRS include FILES include/CanTp.h
)
target_link_libraries(aosar_comm_headers INTERFACE aosar_cantp_headers)
target_link_libraries(aosar_comm_layouts INTERFACE aosar_cantp_headers)
target_include_directories(aosar_comm_layouts INTERFACE config)

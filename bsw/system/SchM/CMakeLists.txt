# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_schm INTERFACE)
add_library(AOSAR::SchM ALIAS aosar_schm)
target_link_libraries(aosar_schm INTERFACE AOSAR::Types)
target_sources(aosar_schm INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/SchM_Com.h include/SchM_Com_Type.h include/Rte_Type.h
)

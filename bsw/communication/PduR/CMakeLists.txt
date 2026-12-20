# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config)
aosar_add_comm(aosar_pdur PduR AOSAR::ConfigHeaders)
add_library(AOSAR::PduR ALIAS aosar_pdur)
target_sources(aosar_pdur PUBLIC
    FILE_SET HEADERS FILES include/PduR_LSduR.h include/PduR_Com.h
    include/PduR_CanTp.h
)

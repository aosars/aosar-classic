# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config include)
aosar_add_comm(aosar_lsdur LSduR AOSAR::ConfigHeaders)
add_library(AOSAR::LSduR ALIAS aosar_lsdur)
target_sources(aosar_lsdur PUBLIC
    FILE_SET HEADERS FILES
        include/LSduR_CanIf.h include/LSduR_PduR.h include/LSduR_CanTp.h
)
if(aosar_nm_modules)
    target_sources(aosar_lsdur PUBLIC
        FILE_SET HEADERS FILES include/LSduR_CanNm.h include/LSduR_OsekNm.h
    )
endif()

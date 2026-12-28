# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_schm INTERFACE)
add_library(AOSAR::SchM ALIAS aosar_schm)
target_link_libraries(aosar_schm INTERFACE AOSAR::Types)
target_sources(aosar_schm INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/SchM_Com.h include/SchM_Com_Type.h include/Rte_Type.h
        include/SchM_CanSM.h include/SchM_CanSM_Type.h
        include/Rte_ComM_Type.h include/SchM_CanTp.h include/SchM_ComM.h
)
if(aosar_nm_modules)
    target_sources(aosar_schm INTERFACE FILE_SET HEADERS FILES
        include/SchM_CanNm.h include/SchM_CanNm_Type.h
        include/SchM_OsekNm.h include/SchM_OsekNm_Type.h
    )
endif()

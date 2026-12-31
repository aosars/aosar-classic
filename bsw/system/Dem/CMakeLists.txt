# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_dem STATIC src/Dem.c)
add_library(AOSAR::Dem ALIAS aosar_dem)
aosar_configure_c11(aosar_dem)
target_link_libraries(aosar_dem PUBLIC AOSAR::ConfigHeaders
    PRIVATE aosar_memmap AOSAR::Det)
target_sources(aosar_dem PUBLIC
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/Dem.h include/Dem_Dcm.h include/SchM_Dem.h
        include/Rte_Dem_Type.h
)
target_include_directories(aosar_dem PRIVATE config)
if(AOSAR_ENABLE_DEM_STATUS)
    target_sources(aosar_dem PRIVATE src/Dem_Status.c)
    if(DemDtc IN_LIST aosar_status_tables)
        target_sources(aosar_dem PRIVATE src/Dem_Entries.c)
    endif()
    target_sources(aosar_dem PUBLIC FILE_SET HEADERS
        FILES include/Aosar_Dem.h)
endif()
if(TARGET aosar_nvm)
    target_sources(aosar_dem PRIVATE src/Dem_Storage.c)
    target_link_libraries(aosar_dem PUBLIC AOSAR::NvM)
endif()

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

if(NOT AOSAR_MEMMAP_DIR)
    set(mapping_dir "${CMAKE_CURRENT_BINARY_DIR}/memmap")
    foreach(module IN ITEMS ${aosar_comm_modules} ${aosar_nm_modules}
                            Det Dem NvM)
        string(TOUPPER "${module}" prefix)
        configure_file(MemMap.h.in "${mapping_dir}/${module}_MemMap.h" @ONLY)
    endforeach()
    target_include_directories(aosar_memmap INTERFACE "${mapping_dir}")
endif()

target_include_directories(aosar_det PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_sources(aosar_det PRIVATE host_det_stop.c)

add_library(aosar_host_schm STATIC host_schm.c)
aosar_configure_c11(aosar_host_schm)
target_link_libraries(aosar_host_schm PUBLIC AOSAR::SchM)

target_include_directories(aosar_comm_headers INTERFACE include)
option(AOSAR_CAN_DEV_ERROR_DETECT "Report Can_Write development errors" OFF)
add_library(aosar_host_can STATIC host_can_tx.c host_can_complete.c)
aosar_configure_c11(aosar_host_can)
if(CMAKE_GENERATOR MATCHES "Ninja")
    aosar_track_ecu_inputs(aosar_host_can)
endif()
target_link_libraries(aosar_host_can
    PUBLIC AOSAR::Types
    PRIVATE AOSAR::ConfigHeaders aosar_comm_headers aosar_comm_layouts
        AOSAR::Det
)
if(AOSAR_CAN_DEV_ERROR_DETECT)
    target_compile_definitions(aosar_host_can PUBLIC
        CAN_DEV_ERROR_DETECT=STD_ON
    )
endif()
target_sources(aosar_host_can PUBLIC
    FILE_SET HEADERS BASE_DIRS include
    FILES include/Can.h include/Can_Cfg.h include/Aosar_HostCan.h
)

add_library(aosar_host INTERFACE)
add_library(AOSAR::Host ALIAS aosar_host)
target_sources(aosar_host INTERFACE
    FILE_SET HEADERS BASE_DIRS include FILES
        include/BswM_CanSM.h
        include/Aosar_HostCanPn.h
)
# Requests and confirmations traverse the same archives in opposite orders.
function(aosar_link_host_modules target scope com)
    if(NOT AOSAR_ENABLE_COMM)
        # The application retains the CanSM callback in legacy builds.
        set(api "${PROJECT_SOURCE_DIR}/bsw/communication/ComM/include")
        target_sources(${target} ${scope}
            FILE_SET HEADERS BASE_DIRS "${api}" FILES "${api}/ComM.h"
        )
    endif()
    set(modules ${comm_targets} aosar_host_can)
    if(AOSAR_ENABLE_DEM)
        list(APPEND modules AOSAR::Dem)
    endif()
    list(TRANSFORM modules REPLACE "^AOSAR::Com$" "${com}")
    if(CMAKE_LINK_GROUP_USING_RESCAN_SUPPORTED)
        set(modules "$<LINK_GROUP:RESCAN,${modules}>")
    endif()
    target_link_libraries(${target} ${scope} ${modules})
endfunction()

aosar_link_host_modules(aosar_host INTERFACE AOSAR::Com)
target_link_libraries(aosar_host INTERFACE
    AOSAR::Det
    aosar_host_schm
    $<TARGET_OBJECTS:aosar_host_config>
)
add_dependencies(aosar_host aosar_check_config)

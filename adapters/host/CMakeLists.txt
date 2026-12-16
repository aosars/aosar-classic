# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_det PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(aosar_host_schm STATIC host_schm.c)
aosar_configure_c11(aosar_host_schm)
target_link_libraries(aosar_host_schm PUBLIC AOSAR::SchM)

target_include_directories(aosar_comm_headers INTERFACE include)
add_library(aosar_host_can STATIC host_can_tx.c host_can_complete.c)
aosar_configure_c11(aosar_host_can)
target_link_libraries(aosar_host_can
    PUBLIC AOSAR::Types
    PRIVATE AOSAR::ConfigHeaders aosar_comm_headers
)
target_sources(aosar_host_can PUBLIC
    FILE_SET HEADERS BASE_DIRS include
    FILES include/Can.h include/Aosar_HostCan.h
)

add_library(aosar_host INTERFACE)
add_library(AOSAR::Host ALIAS aosar_host)
# Requests and confirmations traverse the same archives in opposite orders.
set(host_modules ${comm_targets} aosar_host_can)
if(CMAKE_LINK_GROUP_USING_RESCAN_SUPPORTED)
    set(host_modules "$<LINK_GROUP:RESCAN,${host_modules}>")
endif()
target_link_libraries(aosar_host INTERFACE
    ${host_modules}
    AOSAR::Det
    aosar_host_schm
    $<TARGET_OBJECTS:aosar_host_config>
)
add_dependencies(aosar_host aosar_check_config)

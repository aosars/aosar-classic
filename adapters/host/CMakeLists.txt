# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_det PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(aosar_host_schm STATIC host_schm.c)
aosar_configure_c11(aosar_host_schm)
target_link_libraries(aosar_host_schm PUBLIC AOSAR::SchM)

add_library(aosar_host_can INTERFACE)
target_link_libraries(aosar_host_can INTERFACE AOSAR::Types)
target_sources(aosar_host_can INTERFACE
    FILE_SET HEADERS BASE_DIRS include FILES include/Can.h
)

add_library(aosar_host INTERFACE)
add_library(AOSAR::Host ALIAS aosar_host)
target_link_libraries(aosar_host INTERFACE
    ${comm_targets}
    AOSAR::Det
    aosar_host_schm
    aosar_host_can
    $<TARGET_OBJECTS:aosar_host_config>
)
add_dependencies(aosar_host aosar_check_config)

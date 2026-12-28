# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config)
target_link_libraries(aosar_comm_layouts INTERFACE AOSAR::SchM)
aosar_add_comm(aosar_comm ComM AOSAR::ConfigHeaders)
add_library(AOSAR::ComM ALIAS aosar_comm)
target_sources(aosar_comm PUBLIC FILE_SET HEADERS FILES include/ComM_BswM.h)
if(aosar_nm_modules)
    target_sources(aosar_comm PUBLIC FILE_SET HEADERS FILES include/ComM_Nm.h)
    target_link_libraries(aosar_comm PUBLIC AOSAR::Nm)
endif()

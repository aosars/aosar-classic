# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config include)
aosar_add_comm(aosar_nm Nm AOSAR::ConfigHeaders)
add_library(AOSAR::Nm ALIAS aosar_nm)
target_sources(aosar_nm PUBLIC
    FILE_SET HEADERS FILES include/NmStack_Types.h
)

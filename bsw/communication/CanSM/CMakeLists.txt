# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config)
aosar_add_comm(aosar_cansm CanSM AOSAR::ConfigHeaders)
add_library(AOSAR::CanSM ALIAS aosar_cansm)
target_sources(aosar_cansm PUBLIC FILE_SET HEADERS FILES include/CanSM_CanIf.h)

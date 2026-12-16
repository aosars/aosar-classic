# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config)
aosar_add_comm(aosar_canif CanIf AOSAR::ConfigHeaders)
add_library(AOSAR::CanIf ALIAS aosar_canif)

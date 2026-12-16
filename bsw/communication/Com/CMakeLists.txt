# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_comm_layouts INTERFACE config include)
aosar_add_comm(aosar_com Com AOSAR::ConfigHeaders)
add_library(AOSAR::Com ALIAS aosar_com)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

aosar_add_comm(aosar_cannm CanNm AOSAR::ConfigHeaders)
add_library(AOSAR::CanNm ALIAS aosar_cannm)
target_link_libraries(aosar_cannm PUBLIC AOSAR::Nm
    PRIVATE AOSAR::SchM AOSAR::Det
)

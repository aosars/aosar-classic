# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

aosar_add_comm(aosar_oseknm OsekNm AOSAR::ConfigHeaders)
add_library(AOSAR::OsekNm ALIAS aosar_oseknm)
target_link_libraries(aosar_oseknm PUBLIC AOSAR::Nm
    PRIVATE AOSAR::SchM
)

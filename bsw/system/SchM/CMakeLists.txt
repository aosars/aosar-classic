# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_schm INTERFACE)
add_library(AOSAR::SchM ALIAS aosar_schm)
target_compile_features(aosar_schm INTERFACE c_std_99)
target_sources(aosar_schm INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/SchM_Com.h
)

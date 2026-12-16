# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

target_include_directories(aosar_det PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(aosar_host_schm STATIC host_schm.c)
aosar_configure_c11(aosar_host_schm)
target_link_libraries(aosar_host_schm PUBLIC AOSAR::SchM)

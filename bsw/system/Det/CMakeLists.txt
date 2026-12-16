# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_det STATIC src/Det.c)
add_library(AOSAR::Det ALIAS aosar_det)
aosar_configure_c11(aosar_det)
target_link_libraries(aosar_det PUBLIC AOSAR::Types PRIVATE aosar_memmap)
target_sources(aosar_det PUBLIC
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/Det.h
)

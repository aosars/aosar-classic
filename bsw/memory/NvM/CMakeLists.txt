# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

add_library(aosar_nvm STATIC src/NvM.c src/NvM_Block.c)
add_library(AOSAR::NvM ALIAS aosar_nvm)
aosar_configure_c11(aosar_nvm)
target_link_libraries(aosar_nvm PUBLIC AOSAR::ConfigHeaders
    PRIVATE aosar_memmap AOSAR::Det)
target_sources(aosar_nvm PUBLIC
    FILE_SET HEADERS
    BASE_DIRS include
    FILES include/NvM.h include/SchM_NvM.h include/Aosar_DemNvM.h
)

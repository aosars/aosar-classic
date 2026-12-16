# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(aosar_classic VERSION 0.0.0 LANGUAGES C)

set(aosar_comm_modules CanIf LSduR PduR Com)
list(TRANSFORM aosar_comm_modules PREPEND "AOSAR::"
    OUTPUT_VARIABLE comm_targets
)

add_subdirectory(bsw)
add_subdirectory(config)

if(NOT CMAKE_CROSSCOMPILING)
    add_subdirectory(adapters/host)
elseif(AOSAR_DET_PLATFORM_DIR)
    target_include_directories(aosar_det PRIVATE "${AOSAR_DET_PLATFORM_DIR}")
endif()

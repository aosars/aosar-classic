# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/host" CACHE PATH
    "ECU configuration directory containing include/ and src/"
)

file(REAL_PATH "${AOSAR_CONFIG_DIR}" ecu_dir
    BASE_DIRECTORY "${PROJECT_SOURCE_DIR}"
)
set(ecu_dir "${ecu_dir}" PARENT_SCOPE)

# The selected ECU supplies the communication types for every consumer.
set(headers "${ecu_dir}/include")
target_sources(aosar_types INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${headers}"
    FILES "${headers}/ComStack_Types.h"
)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/host" CACHE PATH
    "ECU configuration directory containing include/ and src/"
)

file(REAL_PATH "${AOSAR_CONFIG_DIR}" ecu_dir
    BASE_DIRECTORY "${PROJECT_SOURCE_DIR}"
)
set(ecu_dir "${ecu_dir}" PARENT_SCOPE)

function(aosar_add_config_headers target)
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE AOSAR::Types)
    foreach(module IN LISTS aosar_comm_modules)
        string(TOUPPER "${module}" prefix)
        if(AOSAR_${prefix}_DEV_ERROR_DETECT)
            set(setting STD_ON)
        else()
            set(setting STD_OFF)
        endif()
        target_compile_definitions(${target} INTERFACE
            ${prefix}_DEV_ERROR_DETECT=${setting}
        )
    endforeach()
endfunction()

aosar_add_config_headers(aosar_config_headers)
add_library(AOSAR::ConfigHeaders ALIAS aosar_config_headers)

# The selected ECU supplies the communication types for every consumer.
set(headers "${ecu_dir}/include")
target_sources(aosar_types INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${headers}"
    FILES "${headers}/ComStack_Types.h"
)

add_library(aosar_host_config OBJECT)
foreach(module IN LISTS aosar_comm_modules)
    target_sources(aosar_config_headers INTERFACE
        FILE_SET HEADERS BASE_DIRS "${headers}"
        FILES "${headers}/${module}_Cfg.h"
    )
    target_sources(aosar_host_config PRIVATE "${ecu_dir}/src/${module}_Cfg.c")
endforeach()
aosar_configure_c11(aosar_host_config)
target_link_libraries(aosar_host_config PRIVATE
    AOSAR::ConfigHeaders aosar_comm_layouts
)

# Check the actual tables on native builds, including non-test consumers.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(aosar_check_config check_config.c)
    aosar_configure_c11(aosar_check_config)
    target_link_libraries(aosar_check_config PRIVATE
        aosar_host_config AOSAR::ConfigHeaders aosar_comm_layouts
    )
    add_custom_command(TARGET aosar_check_config POST_BUILD
        COMMAND aosar_check_config VERBATIM
    )
endif()

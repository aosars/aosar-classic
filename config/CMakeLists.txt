# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

function(aosar_add_config_headers target)
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE AOSAR::Types)
    if(CanTp IN_LIST aosar_table_modules)
        target_compile_definitions(${target} INTERFACE AOSAR_CANTP_TABLES)
    endif()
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

foreach(module IN LISTS aosar_comm_modules)
    target_sources(aosar_config_headers INTERFACE
        FILE_SET HEADERS BASE_DIRS "${headers}"
        FILES "${headers}/${module}_Cfg.h"
    )
endforeach()

if(aosar_nm_modules)
    target_sources(aosar_config_headers INTERFACE
        FILE_SET HEADERS BASE_DIRS "${headers}" FILES "${headers}/Nm_Cfg.h"
    )
endif()

function(aosar_add_config_tables target headers checker)
    # Count initializers without linking or running a target executable.
    add_library(${target} OBJECT
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_metadata.c"
    )
    add_library(${target}_rows OBJECT)
    foreach(lib IN ITEMS ${target} ${target}_rows)
        aosar_configure_c11(${lib})
        target_include_directories(${lib} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
        )
        target_link_libraries(${lib} PRIVATE ${headers} aosar_comm_layouts)
    endforeach()
    foreach(module IN LISTS aosar_table_modules)
        target_sources(${target} PRIVATE "${ecu_dir}/src/${module}_Cfg.c")
    endforeach()
    target_sources(${target}_rows PRIVATE
        "${ecu_dir}/src/CanIf_Cfg.c"
        "${ecu_dir}/src/CanSM_Cfg.c"
        "${ecu_dir}/src/Com_Cfg.c"
    )
    target_compile_definitions(${target}_rows PRIVATE AOSAR_COUNT_ROWS)
    add_custom_target(${target}_count DEPENDS $<TARGET_OBJECTS:${target}_rows>)
    add_dependencies(${target} ${target}_count)
    if(aosar_nm_modules)
        target_sources(${target} PRIVATE "${ecu_dir}/src/Nm_Cfg.c")
    endif()

    # Validate the selected ECU with a host compiler before delivering
    # transport tables. Never execute a cross-compiled checker on the host.
    if(CMAKE_CROSSCOMPILING)
        if(CanTp IN_LIST aosar_table_modules)
            set(native "${CMAKE_CURRENT_BINARY_DIR}/native")
            set(switches)
            foreach(module IN LISTS aosar_comm_modules)
                string(TOUPPER "${module}" prefix)
                set(key "AOSAR_${prefix}_DEV_ERROR_DETECT")
                list(APPEND switches "-D${key}=${${key}}")
            endforeach()
            add_custom_target(aosar_validate_cantp
                COMMAND "${CMAKE_COMMAND}" -E env --unset=CC --unset=CFLAGS
                    --unset=LDFLAGS --unset=CMAKE_TOOLCHAIN_FILE
                    "${CMAKE_COMMAND}" -S "${PROJECT_SOURCE_DIR}" -B "${native}"
                    -G Ninja -DBUILD_TESTING=OFF "-DAOSAR_CONFIG_DIR=${ecu_dir}"
                    "-DCMAKE_BUILD_TYPE=$<CONFIG>" -DAOSAR_CROSS_ECU=ON
                    ${switches}
                COMMAND "${CMAKE_COMMAND}" --build "${native}"
                    --target ${checker}
                VERBATIM
            )
            add_dependencies(${target} aosar_validate_cantp)
            add_dependencies(aosar_cantp aosar_validate_cantp)
        endif()
        return()
    endif()
    # Each native variant checks the same objects it links.
    add_executable(${checker}
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_config.c"
    )
    if(CanTp IN_LIST aosar_table_modules)
        target_sources(${checker} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_cantp.c"
        )
        if(AOSAR_CROSS_ECU)
            target_compile_definitions(${checker} PRIVATE AOSAR_CROSS_ECU)
        endif()
    endif()
    aosar_configure_c11(${checker})
    target_link_libraries(${checker} PRIVATE
        ${target} ${headers} aosar_comm_layouts
    )
    add_custom_command(TARGET ${checker} POST_BUILD
        COMMAND ${checker} VERBATIM
    )
endfunction()

aosar_add_config_tables(aosar_host_config AOSAR::ConfigHeaders
    aosar_check_config
)

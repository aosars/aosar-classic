# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# The C macro STD_OFF would enable an ordinary CMake option.
set(settings AOSAR_COM_DEV_ERROR_DETECT AOSAR_ENABLE_COMM
    AOSAR_ENABLE_DEM AOSAR_ENABLE_DEM_STATUS)
foreach(module IN LISTS aosar_diagnostic_modules)
    string(TOUPPER "${module}" prefix)
    list(APPEND settings AOSAR_${prefix}_DEV_ERROR_DETECT)
endforeach()
if(AOSAR_ENABLE_COMM)
    list(APPEND settings AOSAR_COMM_DEV_ERROR_DETECT)
endif()
foreach(key IN LISTS settings)
    string(TOUPPER "${${key}}" setting)
    if(NOT setting MATCHES "^(ON|OFF|TRUE|FALSE|YES|NO|Y|N|1|0)$")
        message(FATAL_ERROR "Invalid ${key}. Use ON or OFF.")
    endif()
endforeach()

function(aosar_add_config_headers target)
    add_library(${target} INTERFACE)
    target_link_libraries(${target} INTERFACE AOSAR::Types)
    if(AOSAR_ENABLE_DEM)
        target_compile_definitions(${target} INTERFACE AOSAR_NATIVE_DEM)
        if(AOSAR_ENABLE_DEM_STATUS)
            target_compile_definitions(${target} INTERFACE
                AOSAR_NATIVE_DEM_STATUS)
            if(DemDtc IN_LIST aosar_status_tables)
                target_compile_definitions(${target} INTERFACE
                    AOSAR_NATIVE_DEM_DTC)
            endif()
        endif()
        if(NvM IN_LIST aosar_diagnostic_modules)
            target_compile_definitions(${target} INTERFACE AOSAR_NATIVE_DEM_NVM)
        endif()
    endif()
    if(CanTp IN_LIST aosar_table_modules)
        target_compile_definitions(${target} INTERFACE AOSAR_CANTP_TABLES)
    endif()
    foreach(module IN LISTS aosar_comm_modules aosar_diagnostic_modules)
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

# A just-run native tool may still be mapped when LINK reuses its path.
function(aosar_retire_executable target)
    if(MSVC)
        add_custom_command(TARGET ${target} PRE_LINK
            COMMAND "${CMAKE_COMMAND}" "-Dchecker=$<TARGET_FILE:${target}>"
                -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/retire_checker.cmake"
            VERBATIM
        )
    endif()
endfunction()

# Compile the actual ECU initializers with a placeholder, then publish
# the derived constant only to the final table compilation.
function(aosar_cantp_channels target headers)
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/channels/${target}/$<CONFIG>")
    set(header "${dir}/CanTp_Channels.h")
    set(script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/derive_cantp.cmake")
    set(probe "${CMAKE_CURRENT_BINARY_DIR}/channels/probe")
    set(template "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/CanTp_Channels.h.in")
    set(count 0)
    configure_file("${template}" "${probe}/CanTp_Channels.h" @ONLY
        NEWLINE_STYLE LF
    )
    # Reconfigure on a missing placeholder even in incremental native builds.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${probe}/CanTp_Channels.h"
    )
    add_executable(${target}_probe
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/derive_cantp.c" ${ARGN}
    )
    aosar_configure_c11(${target}_probe)
    aosar_retire_executable(${target}_probe)
    target_include_directories(${target}_probe BEFORE PRIVATE
        "${probe}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
    )
    target_link_libraries(${target}_probe PRIVATE
        ${headers} aosar_comm_headers aosar_comm_layouts
    )
    add_custom_command(OUTPUT "${header}"
        COMMAND "${CMAKE_COMMAND}" "-Dprobe=$<TARGET_FILE:${target}_probe>"
            "-Doutput=${header}" -P "${script}"
        DEPENDS ${target}_probe "${script}" "${template}" VERBATIM
    )
    add_custom_target(${target}_generate DEPENDS "${header}")
    add_library(${target} INTERFACE)
    add_dependencies(${target} ${target}_generate)
    target_include_directories(${target} INTERFACE "${dir}")
endfunction()

# Ninja restat compares each output before and after its producer runs.
# Independent libraries must not update another build's input stamps.
function(aosar_track_ecu_inputs target)
    set(dir "${CMAKE_CURRENT_BINARY_DIR}/inputs/${target}")
    set(hdr "${dir}/headers")
    set(stamps)
    foreach(table IN LISTS ARGN)
        get_filename_component(name "${table}" NAME)
        set(stamp "${dir}/${name}.stamp")
        list(APPEND stamps "${stamp}")
        set_property(SOURCE "${table}" APPEND PROPERTY OBJECT_DEPENDS
            "${stamp}" "${hdr}")
    endforeach()
    set(base "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    if(ARGN)
        # Configuration sources use the same headers as the ECU tables.
        foreach(source IN ITEMS check_metadata check_config check_cantp
                                check_dem derive_cantp)
            set_property(SOURCE "${base}/${source}.c" APPEND PROPERTY
                OBJECT_DEPENDS "${hdr}")
        endforeach()
    else()
        # Libraries and tests consume only the headers.
        get_target_property(sources ${target} SOURCES)
        get_target_property(base_dir ${target} SOURCE_DIR)
        foreach(source IN LISTS sources)
            cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY "${base_dir}")
            set_property(SOURCE "${source}" TARGET_DIRECTORY ${target}
                APPEND PROPERTY OBJECT_DEPENDS "${hdr}")
        endforeach()
    endif()
    add_custom_target(${target}_inputs
        BYPRODUCTS "${hdr}" ${stamps}
        COMMAND "${CMAKE_COMMAND}" "-Decu=${ecu_dir}" "-Dpattern=${ecu_glob}"
            "-Dhdr=${hdr}"
            "-Dtables=${ARGN}" "-Dstamps=${stamps}"
            -P "${base}/ecu_inputs.cmake"
        VERBATIM
    )
endfunction()

function(aosar_add_config_tables target headers checker)
    # Count initializers without linking or running a target executable.
    add_library(${target} OBJECT
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_metadata.c"
    )
    # Resolve optional route counts through the same public defaults
    # as the runtime, including a missing CanTp direction in PduR.
    target_link_libraries(${target} PRIVATE aosar_comm_headers)
    if(AOSAR_ENABLE_COMM)
        target_compile_definitions(${target} PRIVATE AOSAR_NATIVE_COMM)
    endif()
    add_library(${target}_rows OBJECT)
    foreach(lib IN ITEMS ${target} ${target}_rows)
        aosar_configure_c11(${lib})
        target_include_directories(${lib} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
        )
        target_link_libraries(${lib} PRIVATE ${headers} aosar_comm_layouts)
    endforeach()
    # A bounded array referenced by CanTp can live in another ECU object.
    set(tables)
    foreach(module IN LISTS aosar_table_modules)
        list(APPEND tables "${ecu_dir}/src/${module}_Cfg.c")
    endforeach()
    if(aosar_nm_modules)
        list(APPEND tables "${ecu_dir}/src/Nm_Cfg.c")
    endif()
    # Keep the application adapter out of the default runtime link.
    # Track backdated replacements in both profiles.
    file(GLOB dem CONFIGURE_DEPENDS "${ecu_glob}/src/Aosar_Dem_Cfg.c")
    set(dem_api "")
    if(dem)
        if(NOT EXISTS "${ecu_dir}/include/Dem_Cfg.h")
            message(FATAL_ERROR "Aosar_Dem_Cfg.c requires include/Dem_Cfg.h")
        endif()
        # Typed event symbols may depend on the integrator's Dem.h.
        file(GLOB api CONFIGURE_DEPENDS "${ecu_glob}/include/Dem.h")
        if(api)
            set(dem_api AOSAR_DEM_API)
        endif()
        target_compile_definitions(${target} PRIVATE AOSAR_DEM_TABLES)
        set(layout "${PROJECT_SOURCE_DIR}/bsw/system/Dem/config")
        target_include_directories(${target} PRIVATE "${layout}")
        if(NvM IN_LIST aosar_diagnostic_modules)
            list(APPEND dem "${ecu_dir}/src/Aosar_DemNvM_Cfg.c")
        endif()
        foreach(table IN LISTS aosar_status_tables)
            list(APPEND dem "${ecu_dir}/src/Aosar_${table}_Cfg.c")
        endforeach()
        if(NOT CMAKE_CROSSCOMPILING OR AOSAR_ENABLE_DEM)
            # Also allow an application to supply its own table object.
            add_library(${checker}_dem STATIC ${dem})
            aosar_configure_c11(${checker}_dem)
            target_link_libraries(${checker}_dem PRIVATE ${headers})
            if(AOSAR_ENABLE_DEM AND target STREQUAL "aosar_host_config")
                target_link_libraries(aosar_dem PRIVATE ${checker}_dem)
            endif()
        endif()
    endif()
    if(CMAKE_GENERATOR MATCHES "Ninja")
        aosar_track_ecu_inputs(${target} ${tables} ${dem})
        if(target STREQUAL "aosar_host_config")
            foreach(module IN LISTS aosar_comm_modules aosar_nm_modules
                                    aosar_diagnostic_modules)
                string(TOLOWER "${module}" name)
                aosar_track_ecu_inputs(aosar_${name})
            endforeach()
        endif()
    endif()
    target_sources(${target} PRIVATE ${tables})
    target_sources(${target}_rows PRIVATE
        "${ecu_dir}/src/CanIf_Cfg.c"
        "${ecu_dir}/src/CanSM_Cfg.c"
        "${ecu_dir}/src/Com_Cfg.c"
    )
    target_compile_definitions(${target}_rows PRIVATE AOSAR_COUNT_ROWS)
    # Ninja needs the objects. Make also needs their producing target.
    add_custom_target(${target}_count DEPENDS $<TARGET_OBJECTS:${target}_rows>)
    add_dependencies(${target}_count ${target}_rows)
    add_dependencies(${target} ${target}_count)

    # Compare the target's Com settings with those used for validation.
    # Transport tables also consume the derived channel header.
    if(CMAKE_CROSSCOMPILING)
        set(native "${CMAKE_CURRENT_BINARY_DIR}/native/$<CONFIG>")
        set(outputs "${native}/config/Aosar_CheckedCom.h")
        target_include_directories(${target} BEFORE PRIVATE "${native}/config")
        target_compile_definitions(${target} PRIVATE
            AOSAR_CHECK_TARGET_COM ${dem_api})
        if(CanTp IN_LIST aosar_table_modules)
            set(dir "${native}/config/channels/${target}_channels/$<CONFIG>")
            target_include_directories(${target} BEFORE PRIVATE "${dir}")
            list(APPEND outputs "${dir}/CanTp_Channels.h")
        endif()
        set(switches)
        foreach(module IN LISTS aosar_comm_modules aosar_diagnostic_modules)
            string(TOUPPER "${module}" prefix)
            set(key "AOSAR_${prefix}_DEV_ERROR_DETECT")
            list(APPEND switches "-D${key}=${${key}}")
        endforeach()
        add_custom_target(aosar_validate_ecu
            BYPRODUCTS ${outputs}
            COMMAND "${CMAKE_COMMAND}" -E env --unset=CC --unset=CFLAGS
                --unset=LDFLAGS --unset=CMAKE_TOOLCHAIN_FILE
                "${CMAKE_COMMAND}" -S "${PROJECT_SOURCE_DIR}" -B "${native}"
                -G Ninja -DBUILD_TESTING=OFF "-DAOSAR_CONFIG_DIR=${ecu_dir}"
                "-DAOSAR_TRUSTED_CONFIG_DIR=${AOSAR_TRUSTED_CONFIG_DIR}"
                "-DCMAKE_BUILD_TYPE=$<CONFIG>" -DAOSAR_CROSS_ECU=ON
                "-DAOSAR_ENABLE_COMM=${AOSAR_ENABLE_COMM}"
                "-DAOSAR_ENABLE_DEM=${AOSAR_ENABLE_DEM}"
                "-DAOSAR_ENABLE_DEM_STATUS=${AOSAR_ENABLE_DEM_STATUS}"
                ${switches}
            COMMAND "${CMAKE_COMMAND}" --build "${native}"
                --target ${checker}
            VERBATIM
        )
        add_dependencies(${target} aosar_validate_ecu)
        if(CanTp IN_LIST aosar_table_modules)
            add_dependencies(aosar_cantp aosar_validate_ecu)
        endif()
        return()
    endif()
    # Each native variant checks the same objects it links.
    add_executable(${checker}
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_config.c"
    )
    aosar_retire_executable(${checker})
    if(AOSAR_ENABLE_COMM)
        target_compile_definitions(${checker} PRIVATE AOSAR_NATIVE_COMM)
    endif()
    if(dem)
        target_include_directories(${checker} PRIVATE "${layout}")
        target_compile_definitions(${checker} PRIVATE AOSAR_DEM_TABLES)
        target_sources(${checker} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_dem.c"
        )
        target_link_libraries(${checker} PRIVATE ${checker}_dem)
        if(MSVC)
            # Consecutive archive edits must not reuse an earlier event table.
            target_link_options(${checker} PRIVATE /INCREMENTAL:NO)
        endif()
    endif()
    if(CanTp IN_LIST aosar_table_modules)
        aosar_cantp_channels(${target}_channels ${headers} ${tables})
        target_link_libraries(${target} PRIVATE ${target}_channels)
        target_sources(${checker} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_cantp.c"
        )
    endif()
    aosar_configure_c11(${checker})
    target_link_libraries(${checker} PRIVATE
        ${target} ${headers} aosar_comm_layouts
    )
    # Only the selected ECU supplies settings to the target. Host test
    # variants may share a build directory and have their own checkers.
    if(AOSAR_CROSS_ECU AND target STREQUAL "aosar_host_config")
        target_compile_definitions(${checker} PRIVATE
            AOSAR_CROSS_ECU ${dem_api})
        # Discover names only. Each compiler evaluates its own definitions,
        # including casts and expressions. Inactive branches add no rows.
        set(event_settings "")
        if(dem)
            set(pattern "DemConf_DemEventParameter_[A-Za-z0-9_]+")
            set(define "^[ \t]*#[ \t]*define[ \t]+(${pattern})[ \t]")
            file(STRINGS "${ecu_dir}/include/Dem_Cfg.h" names
                REGEX "${define}")
            list(TRANSFORM names REPLACE "${define}.*$" "\\1")
            list(REMOVE_DUPLICATES names)
            string(CONCAT row "#ifdef \\1\n        { \"\\1\", \\1 },\n"
                "#endif /* defined(\\1) */")
            list(TRANSFORM names REPLACE "^(${pattern})$" "${row}")
            list(JOIN names "\n" event_settings)
        endif()
        configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ComSettings.h.in"
            Aosar_ComSettings.h @ONLY NEWLINE_STYLE LF)
        target_include_directories(${checker} PRIVATE
            "${CMAKE_CURRENT_BINARY_DIR}")
        set(script "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/check_com.cmake")
        set_property(TARGET ${checker} APPEND PROPERTY LINK_DEPENDS "${script}")
        add_custom_command(TARGET ${checker} POST_BUILD
            BYPRODUCTS Aosar_CheckedCom.h
            COMMAND "${CMAKE_COMMAND}" "-Dchecker=$<TARGET_FILE:${checker}>"
                -P "${script}"
            VERBATIM
        )
    else()
        add_custom_command(TARGET ${checker} POST_BUILD
            COMMAND ${checker} VERBATIM
        )
    endif()
endfunction()

aosar_add_config_tables(aosar_host_config AOSAR::ConfigHeaders
    aosar_check_config
)
if(AOSAR_ENABLE_DEM)
    foreach(module IN LISTS aosar_diagnostic_modules)
        string(TOLOWER "${module}" name)
        string(TOUPPER "${module}" prefix)
        set(det "AOSAR_${prefix}_DEV_ERROR_DETECT")
        target_compile_definitions(aosar_host_config PRIVATE
            AOSAR_EXPECTED_${prefix}_DET=$<BOOL:${${det}}>u)
        if(CMAKE_CROSSCOMPILING)
            add_dependencies(aosar_${name} aosar_host_config)
        else()
            add_dependencies(aosar_${name} aosar_check_config)
        endif()
    endforeach()
endif()
# The selected ECU must preserve the build setting on host and target.
target_compile_definitions(aosar_host_config PRIVATE
    AOSAR_EXPECTED_COM_DET=$<BOOL:${AOSAR_COM_DEV_ERROR_DETECT}>u
    AOSAR_EXPECTED_COMM_DET=$<BOOL:${AOSAR_COMM_DEV_ERROR_DETECT}>u
)

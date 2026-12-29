# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Keep implementation settings private to Classic targets.
function(aosar_configure_c11 target)
    if(CMAKE_CROSSCOMPILING OR NOT PROJECT_IS_TOP_LEVEL)
        set_property(TARGET ${target} PROPERTY EXCLUDE_FROM_ALL ON)
    endif()
    set_target_properties(${target} PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    # Undefined names in #if must not silently select the disabled path.
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /we4668)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wundef -Werror
        )
    endif()
endfunction()

add_library(aosar_types INTERFACE)
add_library(AOSAR::Types ALIAS aosar_types)
target_compile_features(aosar_types INTERFACE c_std_99)
target_sources(aosar_types INTERFACE
    FILE_SET HEADERS
    BASE_DIRS include
    FILES
        include/Aosar_Version.h
        include/Platform_Types.h
        include/Std_Types.h
        include/Can_GeneralTypes.h
)

# The ECU supplies compiler-specific mappings for cross builds.
add_library(aosar_memmap INTERFACE)
if(AOSAR_MEMMAP_DIR)
    target_include_directories(aosar_memmap INTERFACE "${AOSAR_MEMMAP_DIR}")
endif()

# Peer callbacks need declarations without pulling in their implementations.
add_library(aosar_comm_headers INTERFACE)
target_link_libraries(aosar_comm_headers INTERFACE AOSAR::Types)
target_include_directories(aosar_comm_headers INTERFACE
    communication/ComM/include
)

# Only configuration and integration code see all table layouts.
add_library(aosar_comm_layouts INTERFACE)
target_link_libraries(aosar_comm_layouts INTERFACE AOSAR::Types)

# Both normal and instrumented libraries use the module's own sources.
function(aosar_add_comm target module config)
    set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/communication/${module}")
    add_library(${target} STATIC "${dir}/src/${module}.c")
    if(module IN_LIST aosar_pdu_modules)
        target_sources(${target} PRIVATE "${dir}/src/${module}_Tx.c")
        target_include_directories(${target} PRIVATE "${dir}/config")
    endif()
    aosar_configure_c11(${target})
    target_sources(${target} PUBLIC
        FILE_SET HEADERS BASE_DIRS "${dir}/include"
        FILES "${dir}/include/${module}.h"
    )
    target_link_libraries(${target} PUBLIC ${config} PRIVATE
        aosar_comm_headers aosar_memmap
    )
    if(module IN_LIST aosar_nm_modules)
        target_include_directories(${target} PRIVATE
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/communication/Nm/config"
        )
    endif()
    if(module STREQUAL "Com")
        target_sources(${target} PRIVATE
            "${dir}/src/Com_Rx.c" "${dir}/src/Com_TxMode.c"
        )
        target_link_libraries(${target} PRIVATE AOSAR::SchM)
    endif()

    if(module STREQUAL "ComM")
        target_include_directories(${target} PRIVATE "${dir}/config")
        target_link_libraries(${target} PUBLIC AOSAR::SchM)
    endif()

    if(module STREQUAL "CanSM")
        target_include_directories(${target} PRIVATE "${dir}/config")
        target_sources(${target} PRIVATE
            "${dir}/src/CanSM_State.c" "${dir}/src/CanSM_Trcv.c"
        )
        target_link_libraries(${target} PUBLIC AOSAR::SchM)
    endif()

    # Runtime reports remain enabled without development checks.
    string(TOUPPER "${module}" prefix)
    if(module MATCHES "^(CanIf|CanSM|Com)$" OR AOSAR_${prefix}_DEV_ERROR_DETECT)
        target_link_libraries(${target} PRIVATE AOSAR::Det)
    endif()
endfunction()

foreach(module IN LISTS aosar_comm_modules aosar_diagnostic_modules)
    string(TOUPPER "${module}" prefix)
    option(AOSAR_${prefix}_DEV_ERROR_DETECT
        "Enable ${module} development error reporting" OFF
    )
endforeach()
foreach(module IN LISTS aosar_comm_modules aosar_nm_modules)
    target_include_directories(aosar_comm_headers INTERFACE
        communication/${module}/include
    )
    add_subdirectory(communication/${module})
endforeach()
add_subdirectory(system/Det)
if(AOSAR_ENABLE_DEM)
    if(NvM IN_LIST aosar_diagnostic_modules)
        add_subdirectory(memory/NvM)
    endif()
    add_subdirectory(system/Dem)
    target_link_libraries(aosar_com PRIVATE AOSAR::Dem)
    target_link_libraries(aosar_cansm PRIVATE AOSAR::Dem)
endif()
add_subdirectory(system/SchM)

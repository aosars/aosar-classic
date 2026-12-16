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
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Werror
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
        include/Platform_Types.h
        include/Std_Types.h
        include/Can_GeneralTypes.h
)

# Peer callbacks need declarations without pulling in their implementations.
add_library(aosar_comm_headers INTERFACE)
target_link_libraries(aosar_comm_headers INTERFACE AOSAR::Types)

# Only configuration and integration code see all table layouts.
add_library(aosar_comm_layouts INTERFACE)
target_link_libraries(aosar_comm_layouts INTERFACE AOSAR::Types)

# Both normal and instrumented libraries use the module's own sources.
function(aosar_add_comm target module config)
    set(dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/communication/${module}")
    add_library(${target} STATIC "${dir}/src/${module}.c")
    aosar_configure_c11(${target})
    target_sources(${target} PUBLIC
        FILE_SET HEADERS BASE_DIRS "${dir}/include"
        FILES "${dir}/include/${module}.h"
    )
    target_include_directories(${target} PRIVATE "${dir}/config")
    target_link_libraries(${target} PUBLIC ${config} PRIVATE aosar_comm_headers)
    if(module STREQUAL "CanIf" OR module STREQUAL "LSduR" OR
       module STREQUAL "PduR")
        target_sources(${target} PRIVATE "${dir}/src/${module}_Tx.c")
    elseif(module STREQUAL "Com")
        target_link_libraries(${target} PRIVATE AOSAR::SchM)
    endif()

    # CanIf also reports invalid lengths with development checks disabled.
    string(TOUPPER "${module}" prefix)
    if(module STREQUAL "CanIf" OR AOSAR_${prefix}_DEV_ERROR_DETECT)
        target_link_libraries(${target} PRIVATE AOSAR::Det)
    endif()
endfunction()

foreach(module IN LISTS aosar_comm_modules)
    string(TOUPPER "${module}" prefix)
    option(AOSAR_${prefix}_DEV_ERROR_DETECT
        "Enable ${module} development error reporting" OFF
    )
    target_include_directories(aosar_comm_headers INTERFACE
        communication/${module}/include
    )
    add_subdirectory(communication/${module})
endforeach()
add_subdirectory(system/Det)
add_subdirectory(system/SchM)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Exercise the FD shadow and array groups alongside the Classic CAN routes.
include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")
file(COPY "${root}/config/host-three/" DESTINATION "${ecu}")
set(header "${ecu}/include/Com_Cfg.h")
set(table "${ecu}/src/Com_Cfg.c")
set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}" -DBUILD_TESTING=OFF
    "-DCMAKE_C_COMPILER=${compiler}" "-DAOSAR_CONFIG_DIR=${ecu}"
    "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}")
execute_process(COMMAND ${configure} -B native COMMAND_ERROR_IS_FATAL ANY)
set(check "${CMAKE_COMMAND}" --build native --target aosar_check_config)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    # Use host section markers and Det declarations to compile Com with
    # the Generic toolchain. No target code runs on the build machine.
    set(memmap "${CMAKE_CURRENT_BINARY_DIR}/native/adapters/host/memmap")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        "-DCMAKE_C_FLAGS=$ENV{CFLAGS} -DTEST_COM_TARGET"
        "-DAOSAR_MEMMAP_DIR=${memmap}"
        "-DAOSAR_DET_PLATFORM_DIR=${root}/adapters/host"
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
endif()

# Read all six bindings from each recovered object when the host ABI
# is available for both the native and Generic tables.
function(check_events fd byte)
    accept_config()
    read_com_objects("${ecu}" "-DEXPECTED_FD_EVENT=${fd}u"
        "-DEXPECTED_BYTE_EVENT=${byte}u" ${ARGN})
endfunction()

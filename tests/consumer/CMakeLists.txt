# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(host_consumer LANGUAGES C)

set(BUILD_TESTING OFF)
add_compile_definitions(
    "AOSAR_HOST_TX_NOTIFICATIONS=1u && 2u"
    CANSM_TRCV_SUPPORT=STD_ON
)
set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../config/host-three")

# Only change the enabled count. Without grouping, the index check
# compares the CAN FD callback index (1) against the condition, not 2.
set(header "${AOSAR_CONFIG_DIR}/include/Com_Cfg.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${header}")
file(READ "${header}" config)
set(count "#define COM_TX_TIMEOUT_CALLBACK_COUNT")
set(expr "(COM_TX_IPDU_COUNT > 0u) ? 2u : 0u")
string(REPLACE "${count} 2u" "${count} ${expr}" derived "${config}")
if(derived STREQUAL config)
    message(FATAL_ERROR "Missing host-three Tx callback count fixture")
endif()
file(CONFIGURE OUTPUT Com_Cfg.h CONTENT "@derived@" @ONLY)
include_directories(BEFORE "${CMAKE_CURRENT_BINARY_DIR}")
add_subdirectory(../.. classic)

if(MSVC)
    set(CMAKE_C_STANDARD 11)
else()
    set(CMAKE_C_STANDARD 99)
endif()
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# The executable must receive the ECU objects through a private dependency.
add_library(receiver STATIC receiver.c ../support/host_pn.c)
target_link_libraries(receiver PRIVATE AOSAR::Host)
add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE receiver)
enable_testing()
add_test(NAME private_host_link COMMAND consumer)

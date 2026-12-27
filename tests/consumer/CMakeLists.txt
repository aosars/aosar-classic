# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(host_consumer LANGUAGES C)

set(BUILD_TESTING OFF)
add_compile_definitions(
    "AOSAR_HOST_TX_NOTIFICATIONS=1u && 2u"
    AOSAR_HOST_TX_ACK=STD_ON
    AOSAR_TEST_RX_CALLOUT=STD_ON
    AOSAR_TEST_TX_CALLOUT=STD_ON
    CANSM_TRCV_SUPPORT=STD_ON
)
# Exercise an IF-only ECU without a transport configuration.
set(profile "${CMAKE_CURRENT_SOURCE_DIR}/../../config/host-three")
set(AOSAR_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/ecu")
file(GLOB inputs CONFIGURE_DEPENDS RELATIVE "${profile}"
    "${profile}/include/*" "${profile}/src/*"
)
list(REMOVE_ITEM inputs include/CanTp_Cfg.h)
foreach(input IN LISTS inputs)
    configure_file("${profile}/${input}" "ecu/${input}" COPYONLY)
endforeach()

# Keep each count expression and any trailing comment intact. Without
# grouping, a handle comparison binds to the condition instead of the count.
set(prefix "(1u == 0u) ? 1u :")
foreach(module IN ITEMS Com PduR LSduR CanIf Nm)
    set(header "${AOSAR_CONFIG_DIR}/include/${module}_Cfg.h")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${header}")
    file(READ "${header}" config)
    string(REGEX REPLACE "#[ \t]*define[ \t]+([A-Z_]+_COUNT)[ \t]+"
        "#define \\1 ${prefix} " derived "${config}")
    if(derived STREQUAL config)
        message(FATAL_ERROR "Missing host-three counts in ${header}")
    endif()
    if(module STREQUAL "Com")
        # Both CAN FD bindings select index 1 of two callbacks.
        foreach(kind IN ITEMS ACK TIMEOUT)
            string(FIND "${derived}"
                "COM_TX_${kind}_CALLBACK_COUNT ${prefix} 2u" index)
            if(index EQUAL -1)
                message(FATAL_ERROR "Missing derived Tx ${kind} count")
            endif()
        endforeach()
    endif()
    file(CONFIGURE OUTPUT ${module}_Cfg.h CONTENT "@derived@" @ONLY)
endforeach()
include_directories(BEFORE "${CMAKE_CURRENT_BINARY_DIR}")
# Only this fixture, assembled above from the bundled host-three profile.
file(REAL_PATH "${AOSAR_CONFIG_DIR}" AOSAR_TRUSTED_CONFIG_DIR)
add_subdirectory(../.. classic)
if(TARGET AOSAR::CanTp)
    message(FATAL_ERROR "Unexpected CanTp runtime for an IF-only ECU")
endif()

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

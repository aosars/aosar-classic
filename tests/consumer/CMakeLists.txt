# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)
project(host_consumer LANGUAGES C)

set(BUILD_TESTING OFF)
add_compile_definitions(
    AOSAR_HOST_RX_ACK=STD_ON
    AOSAR_HOST_RX_INV=STD_ON
    AOSAR_HOST_RX_NOTIFICATIONS=STD_ON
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
# A quoted include must not find the source template beside receiver.c
# before reaching the copy selected by the ECU.
foreach(file IN ITEMS receiver_hooks.h receiver_notify.h)
    configure_file("${file}" "ecu/include/app/${file}" COPYONLY)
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
        string(REPLACE "#define COM_CFG_H" [=[#define COM_CFG_H
#define COM_USER_CBK_HEADER_FILE "app/receiver_hooks.h"
#define COM_USER_HEADER_INCLUDE "app/receiver_notify.h"]=] derived "${derived}")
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
set(CMAKE_COMPILE_WARNING_AS_ERROR ON)

# The executable must receive the ECU objects through a private dependency.
add_library(receiver STATIC receiver.c ../support/host_pn.c)
target_link_libraries(receiver PRIVATE AOSAR::Host)
if(AOSAR_COM_DEV_ERROR_DETECT)
    target_sources(receiver PRIVATE ../support/host_det.c)
endif()
add_library(bindings OBJECT bindings.c)
target_link_libraries(bindings PRIVATE AOSAR::Com)
add_executable(consumer main.c $<TARGET_OBJECTS:bindings>)
target_link_libraries(consumer PRIVATE receiver)
enable_testing()
add_test(NAME private_host_link COMMAND consumer)

# Change just the selected ECU declaration. Both the application definition
# and its typed table must independently reject the incompatible prototype.
set(slots filter mark_page rx_ack fd_ack)
foreach(slot IN LISTS slots)
    if(slot STREQUAL "filter")
        set(file receiver_hooks.h)
        set(before "const PduInfoType *pdu")
        set(after "PduInfoType *pdu")
    elseif(slot STREQUAL "mark_page")
        set(file receiver_hooks.h)
        set(before "id, PduInfoType *pdu")
        set(after "id, const PduInfoType *pdu")
    elseif(slot STREQUAL "rx_ack")
        set(file receiver_notify.h)
        set(before "void receiver_rx_ack")
        set(after "boolean receiver_rx_ack")
    else()
        set(file receiver_notify.h)
        set(before "receiver_fd_ack(CbkHandleIdType handle)")
        set(after "receiver_fd_ack(void)")
    endif()
    file(READ "${AOSAR_CONFIG_DIR}/include/app/${file}" declared)
    string(REPLACE "${before}" "${after}" wrong "${declared}")
    if(wrong STREQUAL declared)
        message(FATAL_ERROR "Missing declaration for ${slot}")
    endif()
    file(CONFIGURE OUTPUT "bad_${slot}/app/${file}" CONTENT "@wrong@" @ONLY)
    foreach(unit IN ITEMS receiver bindings)
        set(target bad_${slot}_${unit})
        add_library(${target} OBJECT EXCLUDE_FROM_ALL ${unit}.c)
        target_include_directories(${target} BEFORE PRIVATE
            "${CMAKE_CURRENT_BINARY_DIR}/bad_${slot}")
        target_link_libraries(${target} PRIVATE AOSAR::Host)
    endforeach()

    # Compile the renamed reference before testing link failure.
    add_library(ref_${slot} OBJECT bindings.c)
    target_compile_definitions(ref_${slot} PRIVATE
        receiver_${slot}=missing_${slot})
    target_link_libraries(ref_${slot} PRIVATE AOSAR::Com)
    add_executable(unbound_${slot} EXCLUDE_FROM_ALL main.c
        $<TARGET_OBJECTS:ref_${slot}>)
    target_link_libraries(unbound_${slot} PRIVATE receiver)
endforeach()
add_executable(unbound_tables EXCLUDE_FROM_ALL main.c)
target_link_libraries(unbound_tables PRIVATE receiver)
add_test(NAME missing_application_callback
    COMMAND "${CMAKE_COMMAND}" "-Dslots=${slots}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/unbound.cmake")

# Leave just the last slot of each application table null in turn.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS bindings.c)
file(READ bindings.c original)
foreach(slot IN ITEMS filter mark_page rx_ack invalid rx_timeout fd_ack timeout)
    # Replace the table entry only, leaving C11 type checks intact.
    string(REPLACE " &receiver_${slot}" " NULL" invalid "${original}")
    if(invalid STREQUAL original)
        message(FATAL_ERROR "Missing ${slot} binding")
    endif()
    file(CONFIGURE OUTPUT "${slot}/bindings.c" CONTENT "@invalid@" @ONLY)
    add_executable(null_${slot} reject.c "${slot}/bindings.c")
    # Resolve the generated copy's relative test helper include in C11.
    target_include_directories(null_${slot} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(null_${slot} PRIVATE receiver AOSAR::Com)
    if(AOSAR_COM_DEV_ERROR_DETECT)
        # Both directions report the same Com_Init failure.
        add_test(NAME null_${slot} COMMAND "${CMAKE_COMMAND}"
            -DSUITE=invalid_tx "-DPROGRAM=$<TARGET_FILE:null_${slot}>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../check_stop.cmake")
    else()
        add_test(NAME null_${slot} COMMAND null_${slot})
    endif()
endforeach()

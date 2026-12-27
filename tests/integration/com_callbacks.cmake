# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Exercise the FD shadow and array groups alongside the Classic CAN routes.
include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/ecu")
file(COPY "${root}/config/host-three/" DESTINATION "${ecu}")
set(header "${ecu}/include/Com_Cfg.h")
set(table "${ecu}/src/Com_Cfg.c")
set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}" -DBUILD_TESTING=OFF
    "-DCMAKE_C_COMPILER=${compiler}" "-DAOSAR_CONFIG_DIR=${ecu}"
    "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}")
execute_process(COMMAND ${configure} -B native COMMAND_ERROR_IS_FATAL ANY)
set(check "${CMAKE_COMMAND}" --build native --target aosar_check_config)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
endif()

# ECUC_Com_10034. Use the last slot for all three Rx notifications.
# The user handles are independent of the selected callback index.
foreach(feature IN ITEMS ACK INV NOTIFICATIONS)
    change("${header}" "AOSAR_HOST_RX_${feature} STD_OFF"
        "AOSAR_HOST_RX_${feature} STD_ON")
endforeach()
foreach(kind IN ITEMS ACK INV TIMEOUT)
    set(count "COM_RX_${kind}_CALLBACK_COUNT")
    change("${header}" "${count} 1u" "${count} 65536u")
endforeach()
set(ack "TRUE, 65535u, 0x713u")
change("${table}" "TRUE, 0u, 0x713u" "${ack}")
set(timeout ".Notify = TRUE, .CallbackIndex = 65535u, .Handle = 0x701u")
change("${table}" ".Notify = TRUE, .Handle = 0x701u" "${timeout}")
set(leader "COM_INVALID_NOTIFY, .InvalidValue = 0xFFEu")
change("${table}" "COM_INVALID_REPLACE, .InvalidValue = 0xFFEu"
    "${leader}, .CallbackIndex = 65535u, .Handle = 42u")
set(member "COM_INVALID_NOTIFY, .InvalidValue = 0xEu")
change("${table}" "COM_INVALID_REPLACE, .InvalidValue = 0xEu" "${member}")
accept_config()

set(layout "invalid I-PDU or signal layout")
foreach(kind IN ITEMS ACK INV TIMEOUT)
    set(count "COM_RX_${kind}_CALLBACK_COUNT")
    reject_change("${header}" "${count} 65536u" "${count} 65535u" "${layout}")
    reject_change("${header}" "${count} 65536u" "${count} 65537u"
        "Invalid ${count}")
    if(cross)
        set(mismatch "((~0u == 0xFFFFFFFFu) ? 65536u : 0u)")
        reject_change("${header}" "${count} 65536u" "${count} ${mismatch}"
            "Invalid ${count}")
    endif()
endforeach()

# ECUC_Com_00345, ECUC_Com_00520. FdMode may supply its own invalid
# value but only FdCount, the first reference, owns the notification.
reject_change("${table}" "${member}" "${member}, .Handle = 42u" "${layout}")
reject_change("${table}" "${member}" "${member}, .CallbackIndex = 1u"
    "${layout}")
reject_change("${table}" "${member}" "COM_INVALID_REPLACE, .InvalidValue = 1u"
    "${layout}")
reject_change("${table}" "FdCount] = { ${ack}" "FdMode] = { ${ack}" "${layout}")
# Check each unused field on its own, including a non-notifying action.
set(replace "COM_INVALID_REPLACE, .InvalidValue = 0xFFFFu")
foreach(field IN ITEMS CallbackIndex Handle)
    set(stale ".${field} = 1u")
    reject_change("${table}" "${ack}" ".Notify = FALSE, ${stale}" "${layout}")
    reject_change("${table}" "${timeout}" "${stale}" "${layout}")
    reject_change("${table}" "${replace}" "${replace}, ${stale}" "${layout}")
endforeach()
reject_change("${table}" ".FirstRef = 22u," ".FirstRef = 23u," "${layout}")
reject_change("${header}" "COM_RX_MAX_GROUP_SIGNALS          3u"
    "COM_RX_MAX_GROUP_SIGNALS 2u" "${layout}")
reject_change("${header}" "COM_RX_MAX_GROUP_SIGNALS          3u"
    "COM_RX_MAX_GROUP_SIGNALS 0u" "Invalid receive group capacity")
if(cross)
    # C sees one shadow and one array. Preprocessing would compile out
    # shadow access or array access in just one direction.
    foreach(side IN ITEMS RX TX)
        set(key "COM_${side}_SHADOW_COUNT")
        set(one "${key}               1u")
        set(value "((~0u == 0xFFFFFFFFu) ? 1u")
        reject_change("${header}" "${one}" "${key} ${value} : 0u)"
            "Invalid ${side} shadow count")
        reject_change("${header}" "${one}" "${key} ${value} : 2u)"
            "Invalid ${side} group access modes")
    endforeach()
endif()
accept_config()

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
# ECUC_Com_00344. A disabled update bit has no position. A four-bit
# member still owns its substitute, even when the group uses REPLACE.
set(tx "route for I-PDU 1")
reject_change("${table}" ".HasUpdateBit = TRUE, .UpdateBitPosition = 495u"
    ".UpdateBitPosition = 495u" "${layout}")
set(position ".UpdateBitPosition = 503u")
reject_change("${table}" ".HasUpdateBit = TRUE,\n        ${position}"
    "${position}" "${tx}")
reject_change("${table}" ".HasInvalidValue = TRUE, .InvalidValue = 0xFFu"
    ".InvalidValue = 0xFFu" "${tx}")
set(policies "Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {")
set(mode "${policies}\n    [ComConf_ComSignal_FdMode] = {")
foreach(field IN ITEMS FirstTimeoutTicks TimeoutTicks UpdateBitPosition)
    reject_change("${table}" "${policies}" "${mode} .${field} = 1u },"
        "${layout}")
endforeach()
reject_change("${table}" "${policies}" "${mode} .SubstituteValue = 16u },"
    "${layout}")
change("${table}" "${policies}" "${mode} .SubstituteValue = 15u },")
# StatusOffset is a signed seven-bit field. Its wire bits alone cannot
# represent -1 in the table. Accept the sign-extended uint64 instead.
set(offset "${policies}\n    [ComConf_ComSignal_StatusOffset] = {")
reject_change("${table}" "${policies}" "${offset} .SubstituteValue = 127u },"
    "${layout}")
change("${table}" "${policies}" "${offset} .SubstituteValue = UINT64_MAX },")
accept_config()

# ECUC_Com_00183, ECUC_Com_00263. Distinct time bases, inclusive 3600 s.
# A shorter period on the same I-PDU must not hide an oversized row.
set(base_RX "COM_MAIN_RX_TIME_BASE_US 1000u")
set(base_TX "COM_MAIN_TX_TIME_BASE_US 2000u")
change("${header}" "COM_MAIN_RX_TIME_BASE_US 10000u"
    "${base_RX}\n#define ${base_TX}")
set(rx_first ".FirstTimeoutTicks = 3600000u")
set(rx_period ".TimeoutTicks = 3600000u")
change("${table}" ".FirstTimeoutTicks = 20u, .TimeoutTicks = 10u"
    "${rx_first}, ${rx_period}")
set(tx_first ".FirstTimeoutTicks = 1800000u")
set(tx_period ".TimeoutTicks = 1800000u")
set(clear ".ClearUpdateBit = COM_CLEAR_ON_CONFIRMATION,")
change("${table}" "${clear}\n        .FirstTimeoutTicks = 5u"
    "${clear}\n        ${tx_first}")
change("${table}" ".TimeoutTicks = 19u" "${tx_period}")
# SWS_Com_00333. Neither FdCounter nor FdStreamTx is monitored.
change("${table}" ".FirstTimeoutTicks = 1u, .TimeoutTicks = 0u"
    ".FirstTimeoutTicks = UINT32_MAX, .TimeoutTicks = 0u")
set(stream "AOSAR_AT(ComConf_ComIPdu_FdStreamTx){")
change("${table}" "${stream}"
    "${stream}\n        .FirstTimeoutTicks = UINT32_MAX,")
accept_config()
reject_change("${table}" "${rx_first}" ".FirstTimeoutTicks = 3600001u"
    "${layout}")
reject_change("${table}" "${rx_period}" ".TimeoutTicks = 3600001u" "${layout}")
reject_change("${table}" "${tx_first}" ".FirstTimeoutTicks = 1800001u" "${tx}")
reject_change("${table}" "${tx_period}" ".TimeoutTicks = 1800001u" "${tx}")
# Either product would wrap to less than one tick in 32 bits.
reject_change("${table}" "${rx_period}" ".TimeoutTicks = 4294968u" "${layout}")
reject_change("${table}" "${tx_period}" ".TimeoutTicks = 2147484u" "${tx}")
foreach(side IN ITEMS RX TX)
    set(key "COM_MAIN_${side}_TIME_BASE_US")
    foreach(value IN ITEMS 0u 4294967296ULL)
        reject_change("${header}" "${base_${side}}" "${key} ${value}"
            "Invalid ${key}")
    endforeach()
endforeach()
accept_config()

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

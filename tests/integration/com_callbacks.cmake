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
    # Use host section markers and Det declarations to compile Com with
    # the Generic toolchain. No target code runs on the build machine.
    set(memmap "${CMAKE_CURRENT_BINARY_DIR}/native/adapters/host/memmap")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        "-DAOSAR_MEMMAP_DIR=${memmap}"
        "-DAOSAR_DET_PLATFORM_DIR=${root}/adapters/host"
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
endif()

# ECUC_Com_10001, ECUC_Com_10032. Check both selectors independently.
# The callout header can collect several files. Only its name is bounded.
set(guard "#define COM_CFG_H")
set(hooks "#define COM_USER_CBK_HEADER_FILE")
set(user "#define COM_USER_HEADER_INCLUDE")
set(name "abcdefghijklmnopqrstuvwxyz1234.h")
set(long "x${name}")
set(inc "${ecu}/include")
file(READ "${header}" original_header)
function(callback_header file role body)
    set(macro "AOSAR_TEST_${role}_H")
    string(CONCAT content "/* Copyright 2026 AOSAR */\n"
        "/* SPDX-License-Identifier: Apache-2.0 */\n"
        "/** @file ${file}\n * @brief Declare ${role} callbacks.\n */\n"
        "#ifndef ${macro}\n#define ${macro}\n"
        "${body}\n#endif /* ${macro} */\n")
    write_input("${inc}/${file}" "${content}")
endfunction()
set(types "#include \"ComStack_Types.h\"\n#include \"Std_Types.h\"\n")
set(stop "void Com_HostTxError(CbkHandleIdType handle)")
callback_header(a RX
    "${types}boolean test_rx(PduIdType id, const PduInfoType *pdu);")
callback_header(second.h TX
    "${types}boolean test_tx(PduIdType id, PduInfoType *pdu);")
callback_header("${name}" HOOKS "#include \"a\"\n#include \"second.h\"")
callback_header("${long}" USER "${types}${stop};")
# Include each header first and twice in its own caller translation unit.
if(msvc)
    set(syntax /std:c11 /W4 /WX /Zs)
else()
    set(syntax -std=c99 -pedantic-errors -Wall -Wextra -Werror -fsyntax-only)
endif()
foreach(file IN ITEMS a second.h "${name}" "${long}")
    file(WRITE header.c "#include \"${file}\"\n#include \"${file}\"\n")
    execute_process(COMMAND "${compiler}" ${syntax} "-I${inc}"
        "-I${root}/bsw/include" header.c COMMAND_ERROR_IS_FATAL ANY)
endforeach()
reject_change("${header}" "${guard}" "${guard}\n${hooks} \"absent_hook.h\""
    "absent_hook.h")
reject_change("${header}" "${guard}" "${guard}\n${user} \"absent_user.h\""
    "absent_user.h")
reject_change("${header}" "${guard}" "${guard}\n${hooks} \"\""
    "empty filename|C1083|C2006|Invalid COM_USER_CBK_HEADER_FILE")
change("${header}" "${guard}" "${guard}\n${hooks} \"a\"")
accept_config()
reject_change("${header}" "${hooks} \"a\"" "${hooks} \"${long}\""
    "Invalid COM_USER_CBK_HEADER_FILE")
change("${header}" "${hooks} \"a\""
    "${hooks} \"${name}\"\n${user} \"${long}\"")
accept_config()
foreach(path IN ITEMS second.h "${long}")
    reject_change("${inc}/${path}" "#ifndef" "#error selected_header\n#ifndef"
        "selected_header")
    accept_config()
endforeach()

# TX_ERR is a direct function pointer in the ECU table. Its declaration
# comes solely from the user header and the checker needs the definition.
file(READ "${table}" original_table)
change("${header}" "AOSAR_TEST_TX_STOP STD_OFF" "AOSAR_TEST_TX_STOP STD_ON")
change("${header}" "${stop};" "/* Declared by COM_USER_HEADER_INCLUDE. */")
reject_config("Com_HostTxError")
write_input("${table}" "${original_table}\n${stop} { (void)handle; }\n")
accept_config()
# MSVC C4113 reports the incompatible pointer type without the symbol.
reject_change("${inc}/${long}" "CbkHandleIdType handle" "void"
    "Com_HostTxError|C4113")
accept_config()
write_input("${header}" "${original_header}")
write_input("${table}" "${original_table}")

# ECUC_Com_10047. Keep symbol definitions independent of Com's references.
set(layout "invalid I-PDU or signal layout")
set(events "${inc}/Dem_Cfg.h")
set(dem "${inc}/Dem.h")
configure_file("${root}/tests/support/dem/Dem.h" "${dem}" COPYONLY)
change("${dem}" "#define DEM_H" "#define DEM_H\n#define AOSAR_TEST_DEM_CFG")
change("${header}" "COM_RX_TIMEOUT_DEM STD_OFF"
    "COM_RX_TIMEOUT_DEM STD_ON\n#define COM_TX_TIMEOUT_DEM STD_ON")
function(check_events fd byte)
    accept_config()
    read_com_objects("${ecu}" "-DEXPECTED_FD_EVENT=${fd}u"
        "-DEXPECTED_BYTE_EVENT=${byte}u" ${ARGN})
endfunction()
# Only Retry binds both FD Tx groups and the typed CommandState event.
set(retry "AOSAR_HOST_TX_RETRY")
check_events(65535 50 -DTEST_DEFAULT_EVENTS)
change("${header}" "${retry} STD_OFF" "${retry} STD_ON")
check_events(65535 50)
set(symbol "DemConf_DemEventParameter")
set(rx ".TimeoutEvent = ${symbol}_FdRecord,")
set(command ".TimeoutEvent = ${symbol}_CommandByte,")
set(shared ".TimeoutEvent = ${symbol}_BatteryVoltage,")
set(count "COM_TIMEOUT_EVENT_COUNT")
set(bad "Invalid Com timeout event table")
set(tx0 "route for I-PDU 0")
# Drop ID 50 but retain its reference. A stale table cannot repair the
# missing binding. Then share event 1 without restoring the removed row.
change("${table}" "    ${symbol}_CommandByte,\n" "")
change("${header}" "${count} 6u" "${count} 5u")
reject_config("${tx0}")
reject_config("${tx0}")
change("${table}" "${command}" "${shared}")
check_events(65535 1 -DTEST_REDUCED_EVENTS)
change("${header}" "${count} 5u" "${count} 6u")
reject_config("Unexpected ECU table length")
change("${table}" "    ${symbol}_FdRecord,\n};"
    "    ${symbol}_CommandByte,\n    ${symbol}_FdRecord,\n};")
check_events(65535 1)
write_input("${table}" "${original_table}")
check_events(65535 50)
# Rebind the array group without moving either endpoint of the table.
set(page "FdPageTx       47u")
change("${events}" "${page}" "FdPageTx 46u")
check_events(65535 50 -DTEST_PAGE_REMAP)
change("${events}" "FdPageTx 46u" "${page}")
check_events(65535 50)
# Keep both range errors strictly ordered. Check duplicates separately.
set(last "FdRecord       65535u")
change("${events}" "${last}" "FdRecord 65534u")
check_events(65534 50)
change("${events}" "FdRecord 65534u" "${last}")
reject_change("${events}" "BatteryVoltage 1u" "BatteryVoltage 0u" "${bad}")
check_events(65535 50)
reject_change("${events}" "${last}" "FdRecord 65536u" "${bad}")
accept_config()
reject_change("${events}" "CommandByte    50u" "CommandByte 49u" "${bad}")
accept_config()
reject_change("${events}" "${last}" "FdRecord 46u" "${bad}")
accept_config()
reject_change("${events}" "_FdRecord " "_Missing " "${symbol}_FdRecord")
reject_change("${table}" "    ${symbol}_FdRecord,\n};" "};"
    "Unexpected ECU table length")
reject_change("${header}" "${count} 6u" "${count} 65536u" "Invalid ${count}")
if(cross)
    set(mismatch "((~0u == 0xFFFFFFFFu) ? 6u : 0u)")
    reject_change("${header}" "${count} 6u" "${count} ${mismatch}"
        "Invalid ${count}")
endif()
accept_config()
foreach(id IN ITEMS 46u 65537u)
    reject_change("${table}" "${rx}" ".TimeoutEvent = ${id}," "${layout}")
    accept_config()
    reject_change("${table}" "${command}" ".TimeoutEvent = ${id}," "${tx0}")
    accept_config()
endforeach()
# Neither a later group member nor an unmonitored signal owns a reference.
set(policies "Com_RxPolicies[COM_RX_SIGNAL_COUNT] = {")
reject_change("${table}" "${policies}"
    "${policies}\n    [ComConf_ComSignal_FdMode] = { ${shared} }," "${layout}")
reject_change("${table}" ".TimeoutTicks = 0u, .Action = COM_RX_REPLACE"
    ".TimeoutTicks = 0u, ${shared} .Action = COM_RX_REPLACE" "${layout}")
accept_config()

# The checker never calls Dem. Compile the actual module against the ECU API.
function(check_dem_api before after reason)
    file(READ "${dem}" saved)
    change("${dem}" "${before}" "${after}")
    reject(native aosar_com "${reason}")
    if(cross)
        reject(cross aosar_com "${reason}")
    endif()
    write_input("${dem}" "${saved}")
    execute_process(COMMAND "${CMAKE_COMMAND}" --build native --target aosar_com
        COMMAND_ERROR_IS_FATAL ANY)
    if(cross)
        execute_process(COMMAND "${CMAKE_COMMAND}" --build cross
            --target aosar_com COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()
check_dem_api("uint16 Dem_EventIdType" "uint8 Dem_EventIdType"
    "Invalid Dem event types")
check_dem_api("uint8 Dem_EventStatusType" "uint16 Dem_EventStatusType"
    "Invalid Dem event types")
check_dem_api("uint16 Dem_EventIdType" "const uint16 Dem_EventIdType"
    "Invalid Dem event types")
check_dem_api("uint8 Dem_EventStatusType" "volatile uint8 Dem_EventStatusType"
    "Invalid Dem event types")
check_dem_api("PREPASSED 2u" "PREPASSED 3u" "Invalid Dem deadline statuses")
check_dem_api("PREFAILED 3u" "PREFAILED 2u" "Invalid Dem deadline statuses")
check_dem_api("Dem_EventIdType EventId," "uint8 EventId,"
    "Invalid Dem_SetEventStatus")
check_dem_api("Dem_EventStatusType EventStatus" "uint16 EventStatus"
    "Invalid Dem_SetEventStatus")
check_dem_api("Std_ReturnType Dem_SetEventStatus" "void Dem_SetEventStatus"
    "Invalid Dem_SetEventStatus")
# The table stays intact. Turning Retry off must clear its three bindings.
change("${header}" "${retry} STD_ON" "${retry} STD_OFF")
check_events(65535 50 -DTEST_DEFAULT_EVENTS)
write_input("${header}" "${original_header}")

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

# SWS_Com_00333. Neither FdCounter nor FdStreamTx is monitored.
change("${table}" ".FirstTimeoutTicks = 1u, .TimeoutTicks = 0u"
    ".FirstTimeoutTicks = UINT32_MAX, .TimeoutTicks = 0u")
set(stream "AOSAR_AT(ComConf_ComIPdu_FdStreamTx){")
change("${table}" "${stream}"
    "${stream}\n        .FirstTimeoutTicks = UINT32_MAX,")

# ECUC_Com_00183, ECUC_Com_00263. Check each interval before choosing
# a minimum. Zero here omits the macro and retains the full tick range.
function(check_deadlines rx_us tx_us)
    message(STATUS "Com deadline bases in us: Rx ${rx_us}, Tx ${tx_us}")
    file(READ "${header}" saved_header)
    file(READ "${table}" saved_table)
    set(bases "")
    foreach(side IN ITEMS rx tx)
        if(${side}_us)
            string(TOUPPER "${side}" key)
            set(us "${${side}_us}")
            string(APPEND bases "#define COM_MAIN_${key}_TIME_BASE_US ${us}u\n")
            math(EXPR ${side}_max "3600000000 / ${us}")
            math(EXPR ${side}_over "${${side}_max} + 1")
        else()
            set(${side}_max 4294967295)
        endif()
    endforeach()
    change("${header}" "#define COM_MAIN_RX_TIME_BASE_US 10000u" "${bases}")

    # Match the whole Rx pair and anchor each Tx field. Equal bases
    # must not make one rejection change both directions.
    set(first ".FirstTimeoutTicks = ")
    set(period ".TimeoutTicks = ")
    set(pair "${first}${rx_max}u, ${period}${rx_max}u")
    set(tx_first "COM_CLEAR_ON_CONFIRMATION,\n        ${first}")
    set(tx_period "#endif /* FdData without repetitions */\n        ${period}")
    change("${table}" "${first}20u, ${period}10u" "${pair}")
    change("${table}" "${tx_first}5u" "${tx_first}${tx_max}u")
    change("${table}" "${tx_period}19u" "${tx_period}${tx_max}u")
    accept_config()
    if(rx_us)
        reject_change("${table}" "${pair}"
            "${first}${rx_over}u, ${period}${rx_max}u" "${layout}")
        reject_change("${table}" "${pair}"
            "${first}${rx_max}u, ${period}${rx_over}u" "${layout}")
    endif()
    if(tx_us)
        foreach(field IN ITEMS tx_first tx_period)
            reject_change("${table}" "${${field}}${tx_max}u"
                "${${field}}${tx_over}u" "${tx}")
        endforeach()
    endif()
    accept_config()
    write_input("${header}" "${saved_header}")
    write_input("${table}" "${saved_table}")
endfunction()

check_deadlines(7 13)
check_deadlines(13 7)
check_deadlines(1 1)
check_deadlines(1001 1999)
check_deadlines(0 13)
check_deadlines(7 0)
check_deadlines(0 0)
check_deadlines(1000 2000)
# Swap the same two periods, including the step from 18 to 17 ticks
# and the tick-only profile on one side.
foreach(periods IN ITEMS "1;2" "999983;1000001" "200000000;200000001"
        "0;1000001")
    check_deadlines(${periods})
    list(REVERSE periods)
    check_deadlines(${periods})
endforeach()

# Either product would wrap to less than one tick in 32 bits.
set(base_RX "COM_MAIN_RX_TIME_BASE_US 1000u")
set(base_TX "COM_MAIN_TX_TIME_BASE_US 2000u")
change("${header}" "COM_MAIN_RX_TIME_BASE_US 10000u"
    "${base_RX}\n#define ${base_TX}")
reject_change("${table}" ".TimeoutTicks = 10u," ".TimeoutTicks = 4294968u,"
    "${layout}")
reject_change("${table}" ".TimeoutTicks = 19u," ".TimeoutTicks = 2147484u,"
    "${tx}")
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

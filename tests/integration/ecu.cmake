# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Build a standalone ECU. No CanTp headers, transport tables or generator.
set(host "${root}/config/host")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/ecu")
set(types "${ecu}/include/ComStack_Types.h")
set(header "${ecu}/include/Com_Cfg.h")
set(table "${ecu}/src/Com_Cfg.c")
set(filters "${ecu}/src/CanIf_Cfg.c")
configure_file("${host}/include/ComStack_Types.h" "${types}" COPYONLY)
foreach(module IN ITEMS CanIf LSduR PduR Com CanSM)
    foreach(path IN ITEMS "include/${module}_Cfg.h" "src/${module}_Cfg.c")
        configure_file("${host}/${path}" "${ecu}/${path}" COPYONLY)
    endforeach()
endforeach()

include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")

set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}"
    "-DCMAKE_C_COMPILER=${compiler}")

function(reject_untrusted)
    execute_process(COMMAND ${configure} ${ARGN} RESULT_VARIABLE status
        OUTPUT_VARIABLE log ERROR_VARIABLE log)
    if(status EQUAL 0 OR
       NOT log MATCHES "External ECU requires AOSAR_TRUSTED_CONFIG_DIR")
        message(FATAL_ERROR "Expected external ECU trust rejection\n${log}")
    endif()
endfunction()

# A cached approval must not follow a change of ECU in the same build.
function(configure_external build)
    set(args -B "${build}" ${ARGN})
    set(selected "-DAOSAR_CONFIG_DIR=${ecu}")
    reject_untrusted(${args} ${selected} -UAOSAR_TRUSTED_CONFIG_DIR)
    # CMake would silently interpret the C token STD_OFF as true.
    execute_process(COMMAND ${configure} ${args} ${selected}
        "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}" -DAOSAR_COM_DEV_ERROR_DETECT=STD_OFF
        RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log)
    if(status EQUAL 0 OR NOT log MATCHES "Invalid AOSAR_COM_DEV_ERROR_DETECT")
        message(FATAL_ERROR "Expected an invalid DET option\n${log}")
    endif()
    execute_process(COMMAND ${configure} ${args} ${selected}
        -DAOSAR_COM_DEV_ERROR_DETECT=ON COMMAND_ERROR_IS_FATAL ANY)
    file(COPY "${ecu}/" DESTINATION "${ecu}-copy")
    reject_untrusted(${args} "-DAOSAR_CONFIG_DIR=${ecu}-copy")
    execute_process(COMMAND ${configure} ${args} ${selected}
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

set(build "${CMAKE_COMMAND}" --build native)
set(check ${build} --target aosar_check_config)
configure_external(native -DBUILD_TESTING=OFF)
execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)

# Restore the original definition after each independent negative case.
function(reject_input file before after reason)
    change("${ecu}/${file}" "${before}" "${after}")
    reject_config("${reason}")
    configure_file("${host}/${file}" "${ecu}/${file}" COPYONLY)
endfunction()

function(reject_header before after reason)
    reject_input(include/ComStack_Types.h "${before}" "${after}" "${reason}")
endfunction()

function(reject_type type original invalid)
    reject_header("${original} ${type}" "${invalid} ${type}"
        "${type} must match")
endfunction()

reject_type(CbkHandleIdType uint16 uint32)
reject_type(NetworkHandleType uint8 uint16)
reject_type(PduIdType uint16 uint32)
reject_type(PduLengthType uint32 uint16)
reject_type(CbkHandleIdType uint16 "const uint16")
reject_type(NetworkHandleType uint8 "const uint8")
reject_type(PduLengthType uint32 "volatile uint32")
reject_header("TP_BS = 0x01" "TP_BS = 0x03" "Transport parameter selectors")
reject_header("PduLengthType TxTpDataCnt" "uint16 TxTpDataCnt"
    "Transport retry field types")
reject_header("uint8 *MetaDataPtr" "const uint8 *MetaDataPtr"
    "MetaDataPtr must match")
change("${types}" "*SduDataPtr;" "*Temporary;")
change("${types}" "*MetaDataPtr;" "*SduDataPtr;")
reject_header("*Temporary;" "*MetaDataPtr;" "PDU field layout")

# Generic uses the host ABI. A real target executable must never run.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    configure_external(cross -DCMAKE_SYSTEM_NAME=Generic
        "-DCMAKE_C_FLAGS=$ENV{CFLAGS} -DTEST_COM_TARGET")
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_host_config)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
    # Both builds have zero slots. Only the metadata switch changes
    # the I-PDU layout. Neither direction supplies a time base here.
    set(meta "#define COM_META_DATA_SUPPORT STD_OFF")
    set(zero [=[#define COM_META_DATA_SUPPORT STD_ON
#define COM_RX_METADATA_COUNT 0u
#define COM_TX_METADATA_COUNT 0u]=])
    reject_target("${header}" "${meta}" "${zero}"
        "Inconsistent COM_META_DATA_SUPPORT")
    foreach(side IN ITEMS RX TX)
        set(key "COM_MAIN_${side}_TIME_BASE_US")
        reject_target("${header}" "${meta}" "${meta}\n#define ${key} 1250u"
            "Inconsistent ${key}")
    endforeach()
endif()

# SWS_CANIF_CONSTR_00017. Neither CAN host offers a retained buffer.
foreach(side IN ITEMS RX TX PDUR)
    if(side STREQUAL "PDUR")
        set(path "${ecu}/include/PduR_Cfg.h")
        set(before "#define PDUR_CFG_H")
        set(after "${before}\n#define PDUR_COM_RELEASE_RX_BUFFER STD_ON")
    else()
        set(path "${header}")
        set(key "#define COM_${side}_RETAINED_COUNT 1u")
        set(before "#define COM_CFG_H")
        set(after "${before}\n#define COM_DMA_THRESHOLD 4u\n${key}")
    endif()
    set(reason "Retained buffers require a different lower interface")
    reject_change("${path}" "${before}" "${after}" "${reason}")
    accept_config()
    if(cross)
        reject_target("${path}" "${before}" "${after}" "${reason}" repeat)
    endif()
endforeach()

# The checker must reject an invalid DET switch before compiling Com.
set(det "#ifndef COM_DEV_ERROR_DETECT")
set(override "#undef COM_DEV_ERROR_DETECT\n#define COM_DEV_ERROR_DETECT")
reject_input(include/Com_Cfg.h "${det}" "${override} STD_OFF\n${det}"
    "Invalid COM_DEV_ERROR_DETECT")
# Switch the same builds back to OFF. Neither checker may keep the old value.
execute_process(COMMAND ${configure} -B native
    -DAOSAR_COM_DEV_ERROR_DETECT=OFF COMMAND_ERROR_IS_FATAL ANY)
if(cross)
    execute_process(COMMAND ${configure} -B cross
        -DAOSAR_COM_DEV_ERROR_DETECT=OFF COMMAND_ERROR_IS_FATAL ANY)
endif()
reject_input(include/Com_Cfg.h "${det}" "${override} STD_ON\n${det}"
    "Invalid COM_DEV_ERROR_DETECT")
reject_input(include/Com_Cfg.h "${det}" "${override} 2u\n${det}"
    "Invalid COM_DEV_ERROR_DETECT")
if(cross)
    # A 32-bit complement in C and a wider one in preprocessing.
    foreach(value IN ITEMS "==" "!=")
        set(mismatch "(~0u ${value} 0xFFFFFFFFu)")
        reject_input(include/Com_Cfg.h "${det}"
            "${override} ${mismatch}\n${det}" "Invalid COM_DEV_ERROR_DETECT")
    endforeach()
endif()
# Both Com Dem switches default to off, even without Dem headers.
set(rx_dem "#define COM_RX_TIMEOUT_DEM            STD_OFF")
change("${header}" "${rx_dem}" "")
accept_config()
configure_file("${host}/include/Com_Cfg.h" "${header}" COPYONLY)

# Check the Rx switch before the disabled DM dependency or a Dem header
# can mask a mismatch between C and preprocessing.
set(switches 2u)
if(cross)
    list(APPEND switches "(~0u == 0xFFFFFFFFu)" "(~0u != 0xFFFFFFFFu)")
endif()
foreach(value IN LISTS switches)
    reject_change("${header}" "${rx_dem}"
        "#define COM_RX_TIMEOUT_DEM ${value}" "Invalid COM_RX_TIMEOUT_DEM")
endforeach()
reject_change("${header}" "${rx_dem}" "#define COM_RX_TIMEOUT_DEM STD_ON"
    "Receive timeout notifications require reception monitoring")
accept_config()
foreach(key IN ITEMS COM_CANCELLATION_SUPPORT COM_TX_TIMEOUT_DEM)
    foreach(value IN LISTS switches)
        reject_input(include/Com_Cfg.h "${det}"
            "#define ${key} ${value}\n${det}" "Invalid ${key}")
    endforeach()
endforeach()
accept_config()

# Reject a value that would otherwise truncate to the legacy zero fill.
set(limit ".PduRId = PduRConf_PduRSrcPdu_Limit,")
change("${table}" "${limit}" "${limit} .UnusedAreasDefault = 256u,")
foreach(attempt RANGE 1 2)
    reject_config("route for I-PDU 1")
endforeach()
change("${table}" "UnusedAreasDefault = 256u" "UnusedAreasDefault = 255u")
accept_config()
reject_input(src/Com_Cfg.c "UnusedAreasDefault = 255u"
    "UnusedAreasDefault = 0xFFFFFFFFu" "route for I-PDU 1")

# The old I-PDU field must fail to compile. Restore the migrated signal
# table with a backdated write and require both checkers to recover.
set(legacy "${limit} .TimeoutTicks = 3u,")
change("${table}" "${limit}" "${legacy}")
reject_config("TimeoutTicks")
change("${table}" "${legacy}" "${limit}")
accept_config()

# A short window can only miss a repetition when a source can request it.
function(check_tx_window expected)
    foreach(command IN ITEMS check cross)
        if(DEFINED ${command})
            execute_process(COMMAND ${${command}}
                OUTPUT_VARIABLE log ERROR_VARIABLE log
                COMMAND_ERROR_IS_FATAL ANY)
            if(log MATCHES "Warning: Com Tx I-PDU 1 ModeTrue")
                set(actual ON)
            else()
                set(actual OFF)
            endif()
            if(NOT actual STREQUAL expected)
                message(FATAL_ERROR "${command} Tx window ${expected}\n${log}")
            endif()
        endif()
    endforeach()
endfunction()
set(short_window [=[.ModeTrue = { .Mode = COM_DIRECT,
            .NumberOfRepetitions = 1u, .RepetitionPeriodTicks = 4u },]=])
set(policy ".TransferProperty = COM_TRIGGERED,")
set(single ".TransferProperty = COM_TRIGGERED_WITHOUT_REPETITION,")
change("${table}" "${limit}" "${limit} ${short_window}")
check_tx_window(ON)
change("${table}" "${policy}" "${single}")
check_tx_window(OFF)
change("${table}" "${single}" "${policy}")
check_tx_window(ON)
change("${table}" "${limit} ${short_window}" "${limit}")

# Existing timeouts need a positive first window, even without callbacks.
set(first ".FirstTimeoutTicks = 5u")
reject_input(src/Com_Cfg.c "${limit}\n        ${first}"
    "${limit} .FirstTimeoutTicks = 0u" "route for I-PDU 1")

# CommandState still monitors the I-PDU. A disabled CommandByte cannot
# bind a timeout notification merely because the I-PDU has a timer.
change("${header}" "AOSAR_HOST_TX_NOTIFICATIONS STD_OFF"
    "AOSAR_HOST_TX_NOTIFICATIONS STD_ON")
reject_input(src/Com_Cfg.c ".TimeoutTicks = 7u" ".TimeoutTicks = 0u"
    "route for I-PDU 0")
function(check_com_objects path length position tx_count)
    read_com_objects("${path}" "-DEXPECTED_LENGTH=${length}u"
        "-DEXPECTED_POSITION=${position}u" "-DEXPECTED_TX_COUNT=${tx_count}u"
        ${ARGN})
endfunction()

function(check_timeout index)
    accept_config()
    check_com_objects("${ecu}" 2 8 2 "-DEXPECTED_TIMEOUT_INDEX=${index}u")
endfunction()

# The final uint16 callback index fits exactly one table size.
set(tout "COM_TX_TIMEOUT_CALLBACK_COUNT")
change("${header}" "${tout} 2u" "${tout} 65537u")
reject_config("Invalid Com Tx timeout callback count")
change("${header}" "${tout} 65537u" "${tout} 65536u")
change("${table}" "{ 1u, 0x412u }" "{ 65535u, 0x412u }")
check_timeout(65535)
change("${header}" "${tout} 65536u" "${tout} 65535u")
foreach(attempt RANGE 1 2)
    reject_config("route for I-PDU 1")
endforeach()
change("${table}" "{ 65535u, 0x412u }" "{ 65534u, 0x412u }")
check_timeout(65534)
if(cross)
    foreach(count IN ITEMS 0u 65536u)
        set(mismatch "((~0u == 0xFFFFFFFFu) ? 2u : ${count})")
        change("${header}" "${tout} 65535u" "${tout} ${mismatch}")
        reject_config("Invalid Com Tx timeout callback count")
        change("${header}" "${tout} ${mismatch}" "${tout} 65535u")
    endforeach()
endif()
change("${table}" "{ 65534u, 0x412u }" "{ 1u, 0x412u }")
change("${header}" "${tout} 65535u" "${tout} 2u")
check_timeout(1)
configure_file("${host}/include/Com_Cfg.h" "${header}" COPYONLY)

# In reference order CommandByte leads, even though CommandState has
# the lower signal handle. Only the leader can carry the group period.
change("${header}" "COM_TX_SHADOW_COUNT               0u"
    "COM_TX_SHADOW_COUNT 2u")
change("${header}" "COM_TX_SIGNAL_GROUP_COUNT         0u"
    "COM_TX_SIGNAL_GROUP_COUNT 2u")
file(APPEND "${table}" [=[
#define COM_TX_GROUP_ROWS { { .FirstRef = 0u, .SignalCount = 2u } }
#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof((const Com_SignalGroupConfigType[])COM_TX_GROUP_ROWS) ==
                   ((COM_TX_SIGNAL_GROUP_COUNT) *
                    sizeof(Com_SignalGroupConfigType)),
               "Unexpected Com_TxSignalGroups length");
#else
const Com_SignalGroupConfigType Com_TxSignalGroups[COM_TX_SIGNAL_GROUP_COUNT] =
    COM_TX_GROUP_ROWS;
#endif /* AOSAR_COUNT_ROWS */
]=])
# Reject a missing row before an array bound can supply a zeroed group.
reject_config("Unexpected Com_TxSignalGroups length")
change("${header}" "COM_TX_SHADOW_COUNT 2u" "COM_TX_SHADOW_COUNT 1u")
change("${header}" "COM_TX_SIGNAL_GROUP_COUNT 2u"
    "COM_TX_SIGNAL_GROUP_COUNT 1u")
reject_config("route for I-PDU 0")
# Clear both three-tick entries. Limit now ignores its first interval.
change("${table}" ".TimeoutTicks = 3u" ".TimeoutTicks = 0u")
accept_config()

# Bind the monitored leader without a user callback. Another member
# cannot borrow its period. Recover with the original zero-event table.
change("${header}" "#define ${tout} 0u" "/* No timeout callbacks. */")
change("${header}" "${det}" "#define COM_TX_TIMEOUT_DEM STD_ON\n${det}")
set(leader ".TimeoutTicks = 7u")
set(event "${leader}, .TimeoutEvent = 65535u")
change("${table}" "${leader}" "${event}")
accept_config()
# Omission accepts pre-resolved IDs. An explicit empty set accepts none.
set(empty "#define COM_TIMEOUT_EVENT_COUNT 0u\n")
reject_change("${header}" "${det}" "${empty}${det}" "route for I-PDU 0")
reject_change("${table}" "${event}" "${leader}, .TimeoutEvent = 65536u"
    "route for I-PDU 0")
accept_config()
set(member ".InitialValue = 1u,\n        },")
set(unmonitored "${member}\n        .TimeoutEvent = 1u,")
change("${table}" "${member}" "${unmonitored}")
reject_config("route for I-PDU 0")
change("${table}" "${unmonitored}" "${member}")
change("${table}" "${event}" "${leader}")
change("${header}" "${det}" "${empty}${det}")
accept_config()
change("${header}" "${empty}" "")
change("${header}" "#define COM_TX_TIMEOUT_DEM STD_ON\n" "")
reject_change("${header}" "${det}"
    "#define COM_TIMEOUT_EVENT_COUNT 1u\n${det}"
    "Invalid COM_TIMEOUT_EVENT_COUNT")
accept_config()

# Stop notifications need a grouped Tx configuration. A PENDING group
# member must not bind the callback of the first referenced signal.
set(groups "COM_IPDU_GROUP_COUNT 0u")
set(stop "COM_TX_ERROR_NOTIFICATION")
if(cross)
    set(mismatch "((~0u == 0xFFFFFFFFu) ? STD_OFF : 2u)")
    change("${header}" "${groups}" "${groups}\n#define ${stop} ${mismatch}")
    reject_config("Invalid Tx error notification switch")
    change("${header}" "\n#define ${stop} ${mismatch}" "")
endif()
change("${header}" "${groups}" "${groups}\n#define ${stop} 2u")
reject_config("Invalid Tx error notification switch")
change("${header}" "${stop} 2u" "${stop} STD_ON")
reject_config("Tx error notifications require Tx I-PDUs and groups")
change("${header}" "${groups}"
    "COM_IPDU_GROUP_COUNT 1u\n#define COM_IPDU_GROUP_REF_COUNT 1u")
set(anchor [=[#include "config_table.h"]=])
set(bindings [=[
#include "Com_GroupConfig.h"
#include "ComStack_Types.h"

static void stopped(CbkHandleIdType handle)
{
    (void)handle;
}

AOSAR_TABLE_CONST Com_IpduGroupConfigType
    AOSAR_TABLE(Com_IpduGroups, COM_IPDU_GROUP_COUNT) = {
    { COM_GROUP_TX, 0u, 1u }
};
AOSAR_TABLE_CONST PduIdType
    AOSAR_TABLE(Com_IpduGroupMembers, COM_IPDU_GROUP_REF_COUNT) = {
    ComConf_ComIPdu_Command
};
#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(Com_IpduGroups, COM_IPDU_GROUP_COUNT);
AOSAR_CHECK_TABLE(Com_IpduGroupMembers, COM_IPDU_GROUP_REF_COUNT);
#endif /* AOSAR_COUNT_ROWS */
]=])
change("${table}" "${anchor}" "${anchor}\n${bindings}")
set(member "ComConf_ComSignal_CommandState - (COM_RX_SIGNAL_COUNT)) {")
set(leader "ComConf_ComSignal_CommandByte - (COM_RX_SIGNAL_COUNT)) {")
set(callback ".ErrorCallback = &stopped, .ErrorHandle = 42u,")
reject_change("${table}" "${member}" "${member} ${callback}"
    "route for I-PDU 0")
change("${table}" "${leader}" "${leader} ${callback}")
# Keep the function bound while checking a stray handle on the next row.
reject_change("${table}" "${member}" "${member} .ErrorHandle = 42u,"
    "route for I-PDU 0")
accept_config()

# Verify both group properties in reference order. A member selector
# is distinct from the transfer property carried by the first reference.
set(changed ".TransferProperty = COM_TRIGGERED_ON_CHANGE,")
set(select ".GroupTransferProperty = COM_GROUP_TRIGGERED_ON_CHANGE,")
set(skip ".GroupTransferProperty = COM_GROUP_PENDING,")
set(standalone "ComConf_ComSignal_LimitValue - (COM_RX_SIGNAL_COUNT)) {")
set(invalid ".TransferProperty = (Com_TransferPropertyType)5u,")
change("${table}" "${policy}" "${invalid}")
reject_config("route for I-PDU 0")
change("${table}" "${invalid}" "${changed}")
change("${table}" "${leader}" "${leader} ${skip}")
reject_config("route for I-PDU 0")
change("${table}" "${member}" "${member} ${select}")
accept_config()
change("${table}" "${changed}" "${policy}")
reject_config("route for I-PDU 0")
change("${table}" "${policy}" "${changed}")
change("${table}" "${standalone}" "${standalone} ${select}")
reject_config("route for I-PDU 1")
change("${table}" "${standalone} ${select}" "${standalone}")
set(bad_member
    ".GroupTransferProperty = (Com_GroupSignalTransferPropertyType)3u,")
change("${table}" "${select}" "${bad_member}")
reject_config("route for I-PDU 0")
change("${table}" "${bad_member}" "${select}")
accept_config()

# A zero-capacity shadow member is valid only when excluded. Exchange
# the layouts and selectors while retaining the first reference's policy.
set(signal_rows "AOSAR_TABLE_CONST Com_TxSignalConfigType")
set(empty "static const Com_ArrayConfigType empty = { 0 };")
set(empty_field [=[.BitPosition = 16u, .Endianness = COM_OPAQUE,
            .Type = COM_UINT8_N, .Array = &empty,]=])
set(byte_field [=[.BitPosition = 16u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0x7Eu,]=])
set(state_field [=[.BitPosition = 0u, .BitSize = 4u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 1u,]=])
change("${table}" "${signal_rows}" "${empty}\n${signal_rows}")
change("${table}" "${byte_field}" "${empty_field}")
accept_config()
change("${table}" "${leader} ${skip}" "${leader} ${select}")
reject_config("route for I-PDU 0")
change("${table}" "${state_field}" "${byte_field}")
change("${table}" "${empty_field}" "${state_field}")
change("${table}" "${byte_field}" "${empty_field}")
reject_config("route for I-PDU 0")
change("${table}" "${member} ${select}" "${member} ${skip}")
accept_config()
change("${table}" "${empty_field}" "${byte_field}")
change("${table}" "${empty}\n${signal_rows}" "${signal_rows}")

# Success needs no timer. Check the callback index separately from the
# application handle, and assign the binding only to the group leader.
set(acks "COM_TX_ACK_CALLBACK_COUNT")
change("${header}" "${stop} STD_ON" "${stop} STD_ON\n#define ${acks} 65537u")
reject_config("Invalid Com Tx acknowledgement count")
change("${header}" "${acks} 65537u" "${acks} 2u")
if(cross)
    # Here C selects two slots, but the wider preprocessor complement
    # would disable the table or omit the callback index check.
    foreach(other_count IN ITEMS 0u 65536u 65537u)
        set(mismatch "((~0u == 0xFFFFFFFFu) ? 2u : ${other_count})")
        change("${header}" "${acks} 2u" "${acks} ${mismatch}")
        reject_config("Invalid Com Tx acknowledgement count")
        change("${header}" "${acks} ${mismatch}" "${acks} 2u")
    endforeach()
endif()
set(binding "static const Com_TxNotificationType ack = { 1u, 65535u };")
change("${table}" "${signal_rows}" "${binding}\n${signal_rows}")
set(notify ".AckNotification = &ack,")
change("${table}" "${member}" "${member} ${notify}")
reject_config("route for I-PDU 0")
change("${table}" "${member} ${notify}" "${member}")
change("${table}" "${leader}" "${leader} ${notify}")
change("${header}" "${acks} 2u" "${acks} 1u")
reject_config("route for I-PDU 0")
change("${header}" "${acks} 1u" "${acks} 2u")
# LimitValue has no timer and no group. A valid index still applies.
change("${table}" "${standalone}" "${standalone} ${notify}")
accept_config()
# The full table accepts every uint16 index, including the last slot.
change("${header}" "${acks} 2u" "${acks} 65536u")
change("${table}" "ack = { 1u, 65535u }" "ack = { 65535u, 65535u }")
accept_config()
change("${header}" "${acks} 65536u" "${acks} 65535u")
reject_config("route for I-PDU 0")
configure_file("${host}/include/Com_Cfg.h" "${header}" COPYONLY)
configure_file("${host}/src/Com_Cfg.c" "${table}" COPYONLY)

# Both I-PDUs still fit the table, and all four signals are assigned once.
# Command now owns every signal. Limit has a valid index but no references.
change("${table}" "3u, .FirstRef = 0u, .SignalCount = 3u"
    "5u, .FirstRef = 0u, .SignalCount = 4u")
change("${table}" ".BitPosition = 7u," ".BitPosition = 31u,")
change("${filters}" ".Length = 3u," ".Length = 5u,")
reject_input(src/Com_Cfg.c ".FirstRef = 3u, .SignalCount = 1u"
    ".FirstRef = 3u, .SignalCount = 0u" "route for I-PDU 1")
configure_file("${host}/src/CanIf_Cfg.c" "${filters}" COPYONLY)

# Both build paths validate controller ownership on the same ECU.
set(canif "${ecu}/include/CanIf_Cfg.h")
set(sm "${ecu}/include/CanSM_Cfg.h")
set(networks "${ecu}/src/CanSM_Cfg.c")
file(READ "${filters}" original_filters)
file(READ "${canif}" single_canif)
change("${sm}" "CANSM_NETWORK_COUNT    1u" "CANSM_NETWORK_COUNT 2u")
change("${sm}" "CANSM_CONTROLLER_COUNT 1u" "CANSM_CONTROLLER_COUNT 2u")
change("${sm}" "CANSM_SINGLE_NETWORK    STD_ON"
    "CANSM_SINGLE_NETWORK STD_OFF")
change("${sm}" "CANSM_SINGLE_CONTROLLER STD_ON"
    "CANSM_SINGLE_CONTROLLER STD_OFF")
change("${networks}" "{ CANIF_CONTROLLER_ID }" "{ 9u, 0u }")
change("${networks}" "} };" [=[}, {
    .Handle = 7u, .ControllerCount = 1u, .BorTxConfirmationPolling = TRUE,
} };]=])
reject_config("Invalid CanSM host binding")
set(multi "#define CANIF_CONTROLLER_COUNT 2u\n#define CANIF_HTH_COUNT 2u")
change("${canif}" "#define CANIF_CONTROLLER_ID"
    "${multi}\n#define CANIF_CONTROLLER_ID")
file(APPEND "${filters}" [=[
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_ControllerIds,
    CANIF_CONTROLLER_COUNT) = { 0u, 9u };
AOSAR_TABLE_CONST uint8 AOSAR_TABLE(CanIf_HohControllers,
    CANIF_HRH_COUNT + CANIF_HTH_COUNT) = { 0u, 9u, 9u, 0u };
#ifdef AOSAR_COUNT_ROWS
AOSAR_CHECK_TABLE(CanIf_ControllerIds, CANIF_CONTROLLER_COUNT);
AOSAR_CHECK_TABLE(CanIf_HohControllers, CANIF_HRH_COUNT + CANIF_HTH_COUNT);
#endif /* defined(AOSAR_COUNT_ROWS) */
]=])
change("${filters}" ".Hrh = 0u,\n        .CanId = 0x456u"
    ".Hrh = 1u,\n        .CanId = 0x456u")
change("${filters}" ".Hth = CANIF_HTH,\n        .CanId = 0x321u"
    ".Hth = 3u,\n        .CanId = 0x321u")
accept_config()
# Deliver WheelData through controller 9 using the shared ingress gate.
execute_process(COMMAND ${configure} -B native -DBUILD_TESTING=ON
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${build} --target test_config_rx
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir native
    -R "^configured_routes$" --no-tests=error --output-on-failure
    COMMAND_ERROR_IS_FATAL ANY)
reject_change("${canif}" "TX_CONFIRM_POLLING_SUPPORT STD_ON"
    "TX_CONFIRM_POLLING_SUPPORT STD_OFF" "network 1 requires CanIf Tx polling")
reject_change("${networks}" "9u, 0u" "9u, 9u" "Invalid CanSM host binding")
reject_change("${networks}" "9u, 0u" "9u, 2u" "Invalid CanSM controller ID")
reject_change("${networks}" ".Handle = 7u" ".Handle = 0u"
    "Invalid CanSM host binding")
reject_change("${networks}" ".ControllerCount = 1u" ".ControllerCount = 2u"
    "Invalid CanSM host binding")
reject_change("${filters}" "0u, 9u, 9u, 0u" "0u, 9u, 9u"
    "Unexpected ECU table length")
reject_change("${filters}" "0u, 9u, 9u, 0u" "0u, 9u, 2u, 0u"
    "Invalid CanIf hardware owners")
reject_change("${filters}" "0u, 9u, 9u, 0u" "0u, 0u, 0u, 0u"
    "Invalid CanIf hardware owners")
reject_change("${filters}" ".Hth = 3u" ".Hth = 4u" "Invalid Com Tx")
reject_change("${filters}" ".Hth = 3u" ".Hth = 1u" "Invalid Com Tx")
accept_config()
if(cross)
    # The target changes only scalar settings. Table sizes still agree.
    reject_target("${sm}" "#define CANSM_NETWORK_HANDLE 0u"
        "#define CANSM_NETWORK_HANDLE 8u" "Inconsistent CANSM_NETWORK_HANDLE")
    reject_target("${canif}" "#define CANIF_CONTROLLER_ID 0u"
        "#define CANIF_CONTROLLER_ID 9u" "Inconsistent CANIF_CONTROLLER_ID")
    set(poll "#define CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT")
    reject_target("${canif}" "${poll} STD_ON" "${poll} STD_OFF"
        "Inconsistent CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT")
endif()
# Only the example application needs the optional default network handle.
change("${networks}" ".Handle = CANSM_NETWORK_HANDLE" ".Handle = 3u")
reject_config("Invalid default CanSM network handle")
change("${sm}" "#define CANSM_NETWORK_HANDLE 0u" "")
accept_config()
# Even an assigned HTH cannot satisfy polling without a routed Tx PDU.
change("${filters}" ".Hth = 3u" ".Hth = 2u")
set(no_tx "network 7 requires a Tx PDU on controller 0")
reject_config("${no_tx}")
# Now controller 0 owns both HRHs and controller 9 owns the only HTH.
change("${filters}" "0u, 9u, 9u, 0u" "0u, 0u, 9u")
change("${canif}" "CANIF_HTH_COUNT 2u" "CANIF_HTH_COUNT 1u")
reject_config("${no_tx}")
change("${networks}" "BorTxConfirmationPolling = TRUE"
    "BorTxConfirmationPolling = FALSE")
accept_config()
file(READ "${sm}" two_sm)
file(READ "${networks}" two_networks)
file(READ "${filters}" two_filters)
# A transmitting first member cannot qualify its receive-only peer.
change("${sm}" "CANSM_NETWORK_COUNT 2u" "CANSM_NETWORK_COUNT 1u")
change("${sm}" "CANSM_SINGLE_NETWORK STD_OFF" "CANSM_SINGLE_NETWORK STD_ON")
change("${networks}" [=[}, {
    .Handle = 7u, .ControllerCount = 1u, .BorTxConfirmationPolling = FALSE,
} };]=] "} };")
change("${networks}" ".ControllerCount = 1u" ".ControllerCount = 2u")
accept_config()
reject_change("${networks}" "BorTxConfirmationPolling = FALSE"
    "BorTxConfirmationPolling = TRUE"
    "network 3 requires a Tx PDU on controller 0")
accept_config()
write_input("${filters}" "${original_filters}")
write_input("${canif}" "${single_canif}")
configure_file("${host}/include/CanSM_Cfg.h" "${sm}" COPYONLY)
configure_file("${host}/src/CanSM_Cfg.c" "${networks}" COPYONLY)
accept_config()

# Compile the real signal bounds without linking fictitious 64K tables.
file(READ "${header}" com)
string(REGEX MATCH "COM_TX_IPDU_COUNT +2u" tx_count "${com}")
change("${header}" "${tx_count}" "COM_TX_IPDU_COUNT 0u")
reject(native aosar_com "Tx signals and timeout callbacks require")
change("${header}" "COM_TX_IPDU_COUNT 0u" "${tx_count}")
string(REGEX MATCH "COM_RX_SIGNAL_COUNT +2u" count "${com}")
change("${header}" "${count}" "COM_RX_SIGNAL_COUNT 1u")
reject(native aosar_com "Each Com Rx I-PDU requires a signal")
# Compile all access paths at the last one-based group index. The
# all-shadow variant also exercises an Rx metadata snapshot.
function(check_group_capacity side)
    file(READ "${header}" shadows)
    execute_process(COMMAND ${build} --target aosar_com
        COMMAND_ERROR_IS_FATAL ANY)
    change("${header}" "COM_ENABLE_SIGNAL_GROUP_ARRAY_API STD_OFF"
        "COM_ENABLE_SIGNAL_GROUP_ARRAY_API STD_ON")
    if(side STREQUAL "RX")
        # Compile array offset setup as well as the public accessors.
        change("${header}" "COM_RX_ARRAY_STORAGE         STD_OFF"
            "COM_RX_ARRAY_STORAGE STD_ON")
        change("${header}" "COM_RX_ARRAY_BYTES           0u"
            "COM_RX_ARRAY_BYTES 65535u")
    endif()
    set(key "COM_${side}_SHADOW_COUNT")
    change("${header}" "${key} 65535u" "${key} 65534u")
    execute_process(COMMAND ${build} --target aosar_com
        COMMAND_ERROR_IS_FATAL ANY)
    if(side STREQUAL "RX")
        change("${header}" "COM_RX_METADATA_SHADOW_COUNT 1u"
            "COM_RX_METADATA_SHADOW_COUNT 0u")
    endif()
    change("${header}" "${key} 65534u" "${key} 0u")
    execute_process(COMMAND ${build} --target aosar_com
        COMMAND_ERROR_IS_FATAL ANY)
    write_input("${header}" "${shadows}")
endfunction()

# Reserve one Rx signal and use every nonzero group index for Tx.
change("${header}" "COM_RX_IPDU_COUNT          2u" "COM_RX_IPDU_COUNT 1u")
change("${header}" "COM_TX_SIGNAL_COUNT            4u"
    "COM_TX_SIGNAL_COUNT 65535u")
change("${header}" "COM_TX_SIGNAL_GROUP_COUNT         0u"
    "COM_TX_SIGNAL_GROUP_COUNT 65535u")
change("${header}" "COM_TX_SHADOW_COUNT               0u"
    "COM_TX_SHADOW_COUNT 65535u")
check_group_capacity(TX)
change("${header}" "COM_RX_SIGNAL_GROUP_COUNT         0u"
    "COM_RX_SIGNAL_GROUP_COUNT 1u")
change("${header}" "COM_RX_SHADOW_COUNT               0u"
    "COM_RX_SHADOW_COUNT 1u")
reject(native aosar_com "Signal groups must fit the one-based group index")
configure_file("${host}/include/Com_Cfg.h" "${header}" COPYONLY)
change("${header}" "${count}" "COM_RX_SIGNAL_COUNT 65532u")
execute_process(COMMAND ${build} --target aosar_com COMMAND_ERROR_IS_FATAL ANY)
change("${header}" "65532u" "65533u")
reject(native aosar_com "Com signal handles must fit")
change("${header}" "65533u" "65536u")
foreach(module IN ITEMS CanIf LSduR PduR Com)
    set(path "${ecu}/include/${module}_Cfg.h")
    file(READ "${path}" cfg)
    string(REGEX REPLACE "(_TX_(ROUTE|PDU|IPDU|SIGNAL)_COUNT +)[24]u"
        "\\1 0u" rx "${cfg}")
    if(rx STREQUAL cfg)
        message(FATAL_ERROR "Missing Tx counts in ${path}")
    endif()
    file(WRITE "${path}" "${rx}")
endforeach()
# An Rx-only ECU may omit Tx shadow storage and unused Rx callback tables.
change("${header}" "#define COM_TX_SHADOW_COUNT               0u" "")
file(READ "${header}" cfg)
foreach(kind IN ITEMS ACK INV TIMEOUT)
    string(REGEX MATCH "#define COM_RX_${kind}_CALLBACK_COUNT +0u"
        zero "${cfg}")
    change("${header}" "${zero}" "")
endforeach()
execute_process(COMMAND ${build} --target aosar_com COMMAND_ERROR_IS_FATAL ANY)

file(READ "${header}" rx_only)
# Neither direction needs a default here. Explicit periods must still
# be positive with Rx monitoring off and no Tx I-PDUs.
set(dm "COM_RX_DM                     STD_OFF")
foreach(side IN ITEMS RX TX)
    set(base "COM_MAIN_${side}_TIME_BASE_US")
    change("${header}" "${dm}" "${dm}\n#define ${base} 0u")
    reject(native aosar_com "Invalid ${base}")
    write_input("${header}" "${rx_only}")
endforeach()

# Exercise the opposite limit, including the Rx metadata snapshot path.
change("${header}" "COM_RX_SIGNAL_GROUP_COUNT         0u"
    "COM_RX_SIGNAL_GROUP_COUNT 65535u")
change("${header}" "COM_RX_SHADOW_COUNT               0u"
    "COM_RX_SHADOW_COUNT 65535u")
set(metadata [=[COM_META_DATA_SUPPORT STD_ON
#define COM_RX_METADATA_COUNT 1u
#define COM_RX_METADATA_SHADOW_COUNT 1u
#define COM_TX_METADATA_COUNT 0u]=])
change("${header}" "COM_META_DATA_SUPPORT STD_OFF" "${metadata}")
check_group_capacity(RX)
write_input("${header}" "${rx_only}")
change("${header}" "65536u" "65537u")
reject(native aosar_com "Com signal handles must fit")
change("${header}" "65537u" "2u")
execute_process(COMMAND ${check} COMMAND_ERROR_IS_FATAL ANY)

# An Rx-only ECU must not reserve Tx groups or a Tx success table.
set(no_tx_groups "COM_TX_SIGNAL_GROUP_COUNT         0u")
set(orphan "COM_TX_SIGNAL_GROUP_COUNT 1u\n#define COM_TX_SHADOW_COUNT 1u")
change("${header}" "${no_tx_groups}" "${orphan}")
reject_config("Each Com group requires a signal in its direction")
change("${header}" "${orphan}" "${no_tx_groups}")
change("${header}" "${groups}" "${groups}\n#define ${acks} 1u")
reject_config("Invalid Com Tx acknowledgement count")
change("${header}" "\n#define ${acks} 1u" "")

# CFG-01..03. Filter identity, unique ownership and shortest frame.
reject_input(src/CanIf_Cfg.c "0x456u" "0x123u" "share a filter key")
set(routes "${ecu}/src/PduR_Cfg.c")
change("${routes}" "ComConf_ComIPdu_StatusIPdu" "COM_RX_IPDU_COUNT")
reject(native aosar_check_config "Invalid PduR route 1")
change("${routes}" "COM_RX_IPDU_COUNT" "ComConf_ComIPdu_WheelIPdu")
reject(native aosar_check_config "invalid I-PDU or signal layout")
configure_file("${host}/src/PduR_Cfg.c" "${routes}" COPYONLY)
reject_input(src/Com_Cfg.c "    ComConf_ComSignal_WheelByte," ""
    "Unexpected ECU table length")
reject_input(src/Com_Cfg.c "    ComConf_ComSignal_WheelByte,"
    "    ComConf_ComSignal_StatusByte," "invalid I-PDU or signal layout")

# Polling is a dependency even on a receive-only ECU.
set(canif "${ecu}/include/CanIf_Cfg.h")
change("${canif}" "TX_CONFIRM_POLLING_SUPPORT STD_ON"
    "TX_CONFIRM_POLLING_SUPPORT STD_OFF")
reject_input(src/CanSM_Cfg.c "BorTxConfirmationPolling = FALSE"
    "BorTxConfirmationPolling = TRUE" "network 0 requires CanIf Tx polling")
change("${canif}" "TX_CONFIRM_POLLING_SUPPORT STD_OFF"
    "TX_CONFIRM_POLLING_SUPPORT STD_ON")
reject_input(src/CanSM_Cfg.c "BorTxConfirmationPolling = FALSE"
    "BorTxConfirmationPolling = TRUE" "network 0 requires a Tx PDU")

# Both controllers can be receive-only. No Tx row or HTH is needed.
file(READ "${canif}" rx_canif)
write_input("${sm}" "${two_sm}")
write_input("${networks}" "${two_networks}")
write_input("${filters}" "${two_filters}")
change("${filters}" "0u, 0u, 9u" "0u, 9u")
string(REPLACE "CANIF_HTH_COUNT 2u" "CANIF_HTH_COUNT 0u" rx_multi "${multi}")
change("${canif}" "#define CANIF_CONTROLLER_ID"
    "${rx_multi}\n#define CANIF_CONTROLLER_ID")
accept_config()
write_input("${canif}" "${rx_canif}")
write_input("${filters}" "${original_filters}")
configure_file("${host}/include/CanSM_Cfg.h" "${sm}" COPYONLY)
configure_file("${host}/src/CanSM_Cfg.c" "${networks}" COPYONLY)
accept_config()

# Run these checks with both the native and Generic build paths.
reject_type(PduIdType uint16 "const uint16")
# Even an IF-only ECU must expose the TP types to C99 clients. Inserting
# a field can silently redirect a positional initializer without changing
# the structure size or the relative order of the required members.
reject_header("} BufReq_ReturnType;" "} OtherResult;" "BufReq_ReturnType")
reject_header("} TPParameterType;" "} OtherParameter;" "TPParameterType")
# A boolean alias folds values 2 and 3 into 1. Never narrow the expected
# encoding through the ECU typedef before comparing it.
function(reject_tp type reason)
    reject_header("} ${type};" "} OtherType;\ntypedef boolean ${type};"
        "${reason}")
    reject_header("} ${type};" "} const ${type};" "${reason}")
    reject_header("} ${type};" "} volatile ${type};" "${reason}")
endfunction()

reject_tp(BufReq_ReturnType "Transport buffer results")
reject_tp(TPParameterType "Transport parameter selectors")
reject_tp(TpDataStateType "Transport data states")
reject_header("BUFREQ_E_BUSY = 0x02" "BUFREQ_E_BUSY = 0x01"
    "Transport buffer results")
reject_header("TP_CONFPENDING = 0x02" "TP_CONFPENDING = 0x01"
    "Transport data states")
reject_header("PduLengthType SduLength;"
    "PduLengthType Extra;\n    PduLengthType SduLength;"
    "PDU field layout")
reject_header("PduLengthType TxTpDataCnt;"
    "PduLengthType Extra;\n    PduLengthType TxTpDataCnt;"
    "Transport retry field layout")
reject_header("} RetryInfoType;" "    uint32 Extra;\n} RetryInfoType;"
    "Transport retry field layout")
if(cross)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
endif()

# Assert the opt-in suite actually ran, including both diagnostic modes.
execute_process(COMMAND ${configure} -B native -DBUILD_TESTING=ON
    -DAOSAR_TEST_REFERENCE_RX=ON COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
set(run "${CMAKE_CTEST_COMMAND}" --test-dir native --no-tests=error
    --output-on-failure)
execute_process(COMMAND ${run} -R "^RX-|^configured_routes$"
    OUTPUT_VARIABLE results RESULT_VARIABLE status)
if(NOT status EQUAL 0 OR NOT results MATCHES "out of 20")
    message(FATAL_ERROR "Expected 19 RX cases and one route test\n${results}")
endif()
set(expected configured_routes RX-05-08-errors)
foreach(id IN ITEMS 01 02 03 04 05 06 07 07-prepare 08)
    list(APPEND expected RX-${id} RX-${id}-det)
endforeach()
foreach(name IN LISTS expected)
    if(NOT results MATCHES "${name} +[.]+ +Passed")
        message(FATAL_ERROR "Missing ${name}\n${results}")
    endif()
endforeach()

change("${table}" ".BitPosition = 8u" ".BitPosition = 9u")
foreach(attempt RANGE 1 2)
    reject_config("invalid I-PDU or signal layout")
endforeach()

# Recover with a different layout. Same numeric ID on Classic and FD.
change("${filters}" "0x456u" "0x40000123u")
change("${filters}" ".MinLength = 2u" ".MinLength = 64u")
change("${table}" ".Length = 2u" ".Length = 64u")
change("${table}" ".BitPosition = 9u" ".BitPosition = 504u")

# Switch both builds in place. Keep the two ECU directories intact so
# the second switch also checks reuse of the first directory's objects.
function(check_selection path length position tx_count)
    set(selected "-DAOSAR_CONFIG_DIR=${path}"
        "-DAOSAR_TRUSTED_CONFIG_DIR=${path}")
    execute_process(COMMAND ${configure} -B native ${selected}
        -DAOSAR_TEST_REFERENCE_RX=OFF COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${build} COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${run} COMMAND_ERROR_IS_FATAL ANY)
    if(NOT cross)
        return()
    endif()

    execute_process(COMMAND ${configure} -B cross ${selected}
        COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${cross} COMMAND_ERROR_IS_FATAL ANY)
    check_com_objects("${path}" "${length}" "${position}" "${tx_count}")
endfunction()

# The original two-byte Classical CAN layout now filters the wheel byte.
# The all-ones route test must still see the updated status byte.
set(other "${ecu}-copy")
change("${other}/src/Com_Cfg.c" "${limit}"
    "${limit} .UnusedAreasDefault = 255u,")
change("${other}/include/Com_Cfg.h" "COM_RX_FILTER                 STD_OFF"
    "COM_RX_FILTER STD_ON")
file(APPEND "${other}/src/Com_Cfg.c" [=[
const Com_RxFilterType Com_RxFilters[COM_RX_SIGNAL_COUNT] = {
    [ComConf_ComSignal_WheelByte] = { .Algorithm = COM_FILTER_NEVER }
};
]=])
check_selection("${ecu}" 64 504 0)
check_selection("${other}" 2 8 2)
check_selection("${ecu}" 64 504 0)

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

set(suite dem_status)
include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")

run_dem(OFF)
if(msvc)
    find_program(shell NAMES pwsh powershell REQUIRED)
    execute_process(COMMAND "${shell}" -NoProfile -NonInteractive -File
        "${CMAKE_CURRENT_LIST_DIR}/dem/relink.ps1" "${c}"
        COMMAND_ERROR_IS_FATAL ANY)
endif()
configure_cross()
accept_config()
set(bad "Invalid native Dem configuration")
reject_change("${policy}" "${cycle_guard}"
    "${cycle_guard}\n#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON"
    "Runtime event availability requires volatile status or ordered entries")
string(CONCAT storage "${cycle_guard}\n#include \"Std_Types.h\"\n"
    "#define AOSAR_DEM_STORAGE_CONDITION_COUNT 1u\n"
    "#define AOSAR_DEM_STORAGE_INITIAL_MASK 1u\n"
    "extern const uint32 Aosar_DemStorageMasks[7];")
reject_change("${policy}" "${cycle_guard}" "${storage}"
    "Unsupported Dem storage condition profile")
accept_config()
# Only ISO 14229-1 is supported. Check before conversion to uint8.
foreach(format IN ITEMS 0 2 3 4 257)
    reject_change("${keys}" "AOSAR_DEM_DTC_TRANSLATION 1u"
        "AOSAR_DEM_DTC_TRANSLATION ${format}u" "Invalid Dem DTC layout")
endforeach()
# Two members use one slot. An unmapped user code consumes none.
change("${dtc}" "16u, 0xffu" "3u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
accept_config()
reject_change("${dtc}" "3u, 0xffu" "2u, 0xffu" "${bad}")
accept_config()
reject_change("${dtc}" "13u, 3u, 2u" "13u, 3u, 4u" "${bad}")
accept_config()
change("${dtc}" "1u, 0x0fu" "8u, 0x0fu")
reject_change("${cycle}" "255u, TRUE, 0u" "255u, TRUE, 2u" "${bad}")
reject_change("${cycle}" "255u, TRUE, 0u" "255u, TRUE, 3u" "${bad}")
reject_change("${cycle}" "7u, FALSE, 0u" "0u, FALSE, 0u" "${bad}")
reject_change("${cycle}" "13u, 2u, 3u" "13u, 3u, 3u" "${bad}")
reject_change("${cycle}" "13u, 2u, 3u" "13u, 2u, 0u" "${bad}")
reject_change("${cycle}" "65535u, 2u" "65534u, 2u" "${bad}")
reject_change("${dtc}" "65535u, 6u, 3u" "65535u, 5u, 3u" "${bad}")
reject_change("${dtc}" "65535u, 6u, 3u" "65535u, 6u, 5u" "${bad}")
reject_change("${dtc}" "0xfffffeu, 0u" "0x123456u, 0u" "${bad}")
reject_change("${dtc}" "0xfffffeu, 0u" "0xffffffu, 0u" "${bad}")
reject_change("${dtc}" "0x100u, 0u" "0xffu, 0u" "${bad}")
reject_change("${dtc}" "0x123456u, 1u" "0x123456u, 2u" "${bad}")
reject_change("${dtc}" "1u, 255u" "2u, 255u" "${bad}")
reject_change("${keys}" "ON_STORAGE STD_ON" "ON_STORAGE STD_OFF" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "#define AOSAR_DEM_COMBINE_ON_STORAGE STD_ON"
        "#define AOSAR_DEM_COMBINE_ON_STORAGE STD_OFF"
        "Inconsistent AOSAR_DEM_COMBINE_ON_STORAGE" repeat)
    reject_target("${keys}" "Aosar_DemStorageTriggerType Trigger;"
        "uint8 Trigger;" "Invalid Dem DTC types")
    reject_target("${policy}" "    uint8 CycleIndex;"
        "    uint16 CycleIndex;" "Invalid Dem cycle types")
endif()
run_dem(ON)

check_uds_changes(both)

# The cycle header exposes the optional APIs to all Dem.h users.
if(cross)
    reject_target("${policy}" "${cycle_guard}" "${visible_switch}"
        "Inconsistent AOSAR_DEM_DTC_SUPPRESSION")
endif()
change("${policy}" "${cycle_guard}" "${visible_switch}")
accept_config()
reject_change("${policy}" "${suppression}"
    "#define AOSAR_DEM_DTC_SUPPRESSION STD_OFF" "Invalid Dem suppression switch")
if(cross)
    reject_target("${policy}" "${visible_switch}" "${cycle_guard}"
        "Inconsistent AOSAR_DEM_DTC_SUPPRESSION")
endif()

# ECUC_Dem_00925..00927. Order within a phase and the phase boundary.
function(check_clear_notifications det monitors)
    unset(suite)
    file(READ "${keys}" old_keys)
    set(api "${ecu}/include/Dem_Externals.h")
    configure_file("${fixture}/Dem_Externals.h" "${api}" COPYONLY)
    set(total "#define AOSAR_DEM_CLEAR_NOTIFY_COUNT 2u")
    set(start "#define AOSAR_DEM_CLEAR_START_COUNT 1u")
    if(monitors)
        string(APPEND start "\n${clear_unmapped}")
    endif()
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    change("${keys}" "${guard}" "${guard}\n${total}\n${start}")
    accept_config()
    run_dem(${det})
    if(monitors AND det)
        reject_change("${keys}" "${clear_unmapped}"
            "#define AOSAR_DEM_CLEAR_UNMAPPED_EVENTS STD_OFF"
            "Invalid Dem unmapped event clear switch")
        accept_config()
        if(cross)
            reject_target("${keys}" "${clear_unmapped}" ""
                "Inconsistent AOSAR_DEM_CLEAR_UNMAPPED_EVENTS")
        endif()
    endif()
    if(NOT monitors)
        foreach(n IN ITEMS 0u 256u)
            reject_change("${keys}" "${total}"
                "#define AOSAR_DEM_CLEAR_NOTIFY_COUNT ${n}"
                "Invalid Dem clear notification counts")
        endforeach()
        foreach(key IN ITEMS total start)
            reject_change("${keys}" "${${key}}" ""
                "Incomplete Dem clear notifications")
        endforeach()
        reject_change("${keys}" "${start}"
            "#define AOSAR_DEM_CLEAR_START_COUNT 3u"
            "Invalid Dem clear notification counts")
        accept_config()
        if(cross)
            reject_target("${keys}" "${start}"
                "#define AOSAR_DEM_CLEAR_START_COUNT 0u"
                "Inconsistent AOSAR_DEM_CLEAR_START_COUNT")
            reject_target("${keys}" "${total}"
                "#define AOSAR_DEM_CLEAR_NOTIFY_COUNT 1u"
                "Inconsistent AOSAR_DEM_CLEAR_NOTIFY_COUNT")
        endif()
        foreach(n IN ITEMS 0u 2u)
            set(split "#define AOSAR_DEM_CLEAR_START_COUNT ${n}")
            change("${keys}" "${start}" "${split}")
            accept_config()
            run_dem(OFF)
            change("${keys}" "${split}" "${start}")
        endforeach()
        file(READ "${api}" header)
        change("${api}" "Log_ClearDtcNotification }" "}")
        reject(native aosar_dem "Invalid Dem clear notification callbacks")
        write_input("${api}" "${header}")
        change("${api}" "Log_ClearDtcNotification }" "0 }")
        change("${api}" "#define DEM_EXTERNALS_H"
            "#define DEM_EXTERNALS_H\n#define TEST_NULL_CLEAR")
        run_dem(OFF)
        file(REMOVE "${api}")
    endif()
    write_input("${keys}" "${old_keys}")
    accept_config()
endfunction()

check_clear_notifications(ON OFF)

# ECUC_Dem_00790. Only an explicit STD_ON narrows the clear scope.
set(combine "#define AOSAR_DEM_COMBINE_ON_STORAGE STD_ON")
set(limited "${combine}\n#define AOSAR_DEM_ONLY_CLEAR_ALL_DTCS STD_ON")
if(cross)
    reject_target("${keys}" "${combine}" "${limited}"
        "Inconsistent AOSAR_DEM_ONLY_CLEAR_ALL_DTCS")
endif()
change("${keys}" "${combine}" "${limited}")
accept_config()
reject_change("${keys}" "ONLY_CLEAR_ALL_DTCS STD_ON"
    "ONLY_CLEAR_ALL_DTCS STD_OFF" "Invalid Dem clear limitation")
if(cross)
    reject_target("${keys}" "#define AOSAR_DEM_ONLY_CLEAR_ALL_DTCS STD_ON"
        "#define AOSAR_DEM_ONLY_CLEAR_ALL_DTCS STD_OFF"
        "Inconsistent AOSAR_DEM_ONLY_CLEAR_ALL_DTCS")
    reject_target("${keys}" "${limited}" "${combine}"
        "Inconsistent AOSAR_DEM_ONLY_CLEAR_ALL_DTCS")
endif()
run_dem(ON)

execute_process(COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=${CMAKE_CURRENT_BINARY_DIR}/native/dem_binding"
    -DSUITE=dem_suppression -P "${root}/tests/check_stop.cmake"
    COMMAND_ERROR_IS_FATAL ANY)

# General only on RAM, both on Classical CAN and event only on CAN FD.
function(check_monitor_changes det)
    file(READ "${policy}" old_policy)
    file(READ "${cycle}" old_cycle)
    file(READ "${api}" old_api)
    set(support "#define AOSAR_DEM_GENERAL_INTERFACE_SUPPORT STD_ON")
    set(general "#define AOSAR_DEM_GENERAL_MONITOR_CHANGE STD_ON")
    set(changes "#define AOSAR_DEM_MONITOR_CHANGE_COUNT 4u")
    if(det OR monitor_only)
        change("${policy}" "${anchor}" "${anchor}\n${support}\n${general}")
    endif()
    if(NOT monitor_only)
        set(indices "0u, 0u, 2u, 6u")
        string(CONCAT extra "${anchor}\n${changes}\n"
            "extern const uint16 Aosar_DemMonitorChangeIndices[4];")
        change("${policy}" "${anchor}" "${extra}")
        change("${policy}" "${initial}"
            "#define AOSAR_DEM_ENABLE_INITIAL_MASK 0x80000003u")
        string(CONCAT updated "${old_cycle}\n"
            "const uint16 Aosar_DemMonitorChangeIndices[4] = { ${indices} };\n")
        write_input("${cycle}" "${updated}")
    endif()
    accept_config()
    run_dem(${det})
    if(det)
        reject_change("${policy}" "${support}" ""
            "Dem general monitor notification requires general")
        reject_change("${policy}" "${support}"
            "#define AOSAR_DEM_GENERAL_INTERFACE_SUPPORT STD_OFF"
            "Invalid Dem general interface support")
        reject_change("${policy}" "${general}"
            "#define AOSAR_DEM_GENERAL_MONITOR_CHANGE STD_OFF"
            "Invalid Dem general monitor notification")
        reject_change("${policy}" "${changes}"
            "#define AOSAR_DEM_MONITOR_CHANGE_COUNT 3u"
            "Invalid Dem monitor change count")
        reject_change("${cycle}" "${indices}" "0u, 2u, 1u, 6u" "${bad}")
        reject_change("${cycle}" "${indices}" "0u, 0u, 2u, 7u" "${bad}")
        accept_config()
        if(cross)
            reject_target("${policy}" "${changes}" ""
                "Inconsistent AOSAR_DEM_MONITOR_CHANGE_COUNT")
            reject_target("${policy}" "${general}" ""
                "Inconsistent AOSAR_DEM_GENERAL_MONITOR_CHANGE")
        endif()
        change("${api}" "Service_DemTriggerOnMonitorStatus }" "}")
        reject(native aosar_dem "Invalid Dem monitor change callbacks")
        foreach(binding IN ITEMS general local)
            write_input("${api}" "${old_api}")
            change("${api}" "#define DEM_EXTERNALS_H"
                "#define DEM_EXTERNALS_H\n#define TEST_NULL_CHANGE")
            if(binding STREQUAL "general")
                change("${api}" "CALLBACK App_DemGeneralTriggerOnMonitorStatus"
                    "CALLBACK 0")
            else()
                change("${api}" "Service_DemTriggerOnMonitorStatus }" "0 }")
            endif()
            run_dem(OFF)
        endforeach()
    endif()
    write_input("${api}" "${old_api}")
    write_input("${cycle}" "${old_cycle}")
    write_input("${policy}" "${old_policy}")
    accept_config()
endfunction()

# Use the same enable groups with optional monitor callbacks.
function(check_initializers det)
    file(READ "${policy}" before_callbacks)
    file(READ "${cycle}" before_indices)
    set(api "${ecu}/include/Dem_Externals.h")
    configure_file("${fixture}/Dem_Externals.h" "${api}" COPYONLY)
    set(indices "0u, 1u, 2u, 4u, 6u")
    set(bound 5u)
    if(monitor_only)
        set(indices "6u")
        set(bound 1u)
    endif()
    set(bindings "#define AOSAR_DEM_INIT_MONITOR_COUNT ${bound}")
    string(CONCAT declaration "${anchor}\n${bindings}\n"
        "extern const uint16 Aosar_DemInitMonitorIndices[${bound}];")
    change("${policy}" "${anchor}" "${declaration}")
    string(CONCAT rows "${before_indices}\n"
        "const uint16 Aosar_DemInitMonitorIndices[${bound}] = "
        "{ ${indices} };\n")
    write_input("${cycle}" "${rows}")
    accept_config()
    run_dem(${det})
    if(NOT monitor_only)
        check_clear_notifications(${det} ON)
    endif()
    check_monitor_changes(${det})
    if(det)
        reject_change("${policy}" "${bindings}"
            "#define AOSAR_DEM_INIT_MONITOR_COUNT 4u"
            "Invalid Dem monitor initialization count")
        reject_change("${cycle}" "${indices}" "0u, 1u, 2u, 2u, 6u" "${bad}")
        reject_change("${cycle}" "${indices}" "0u, 1u, 2u, 4u, 7u" "${bad}")
        accept_config()
        if(cross)
            reject_target("${policy}" "${bindings}" ""
                "Inconsistent AOSAR_DEM_INIT_MONITOR_COUNT")
        endif()
        file(READ "${api}" callbacks)
        change("${api}" "App_DemInitMonitorForService }" "}")
        reject(native aosar_dem "Invalid Dem monitor initialization callbacks")
        write_input("${api}" "${callbacks}")
        change("${api}" "App_DemInitMonitorForService }" "0 }")
        change("${api}" "#define DEM_EXTERNALS_H"
            "#define DEM_EXTERNALS_H\n#define TEST_NULL_INIT")
        run_dem(OFF)
    endif()
    file(REMOVE "${api}")
    write_input("${cycle}" "${before_indices}")
    write_input("${policy}" "${before_callbacks}")
    accept_config()
endfunction()

# Two members of the voltage DTC depend on different conditions.
function(check_conditions det)
    set(suite dem_conditions)
    file(READ "${policy}" old_header)
    file(READ "${cycle}" old_table)
    set(count "#define AOSAR_DEM_ENABLE_CONDITION_COUNT 32u")
    set(initial "#define AOSAR_DEM_ENABLE_INITIAL_MASK 0x80000000u")
    set(anchor "extern const uint32 Aosar_DemCycleLayoutId;")
    string(CONCAT enabled "${anchor}\n${count}\n${initial}\n"
        "extern const uint32 Aosar_DemEnableMasks[AOSAR_DEM_EVENT_COUNT];")
    change("${policy}" "${anchor}" "${enabled}")
    string(CONCAT table "${old_table}\n"
        "const uint32 Aosar_DemEnableMasks[AOSAR_DEM_EVENT_COUNT] = {\n"
        "    0x80000001u, 2u, 1u, 0u, 0x80000000u, 0u, 1u\n};\n")
    write_input("${cycle}" "${table}")
    accept_config()
    run_dem(${det})
    check_initializers(${det})
    if(det)
        reject_change("${policy}" "${initial}" ""
            "Incomplete Dem enable conditions")
        foreach(n IN ITEMS 0 33)
            reject_change("${policy}" "CONDITION_COUNT 32u"
                "CONDITION_COUNT ${n}u" "Invalid Dem enable condition count")
        endforeach()
        reject_change("${policy}" "${initial}"
            "#define AOSAR_DEM_ENABLE_INITIAL_MASK 0x100000000ULL"
            "Invalid Dem enable masks")
        if(cross)
            reject_target("${policy}" "${initial}"
                "#define AOSAR_DEM_ENABLE_INITIAL_MASK 0u"
                "Inconsistent AOSAR_DEM_ENABLE_INITIAL_MASK")
        endif()
        # Narrow the valid range. Check startup and each event separately.
        change("${policy}" "CONDITION_COUNT 32u" "CONDITION_COUNT 2u")
        reject_config("Invalid Dem enable masks")
        change("${policy}" "${initial}"
            "#define AOSAR_DEM_ENABLE_INITIAL_MASK 0u")
        reject_config("${bad}")
        change("${cycle}" "0x80000001u" "3u")
        reject_config("${bad}")
        change("${cycle}" "0x80000000u" "2u")
        accept_config()
    endif()
    write_input("${policy}" "${old_header}")
    write_input("${cycle}" "${old_table}")
    accept_config()
endfunction()

check_conditions(ON)

# ECUC_Dem_00993. Bit one exempts the user memory, not primary.
set(exempt "#define AOSAR_DEM_DTC_SETTING_EXEMPT_MASK 2u")
set(exempt_keys "${limited}\n${exempt}")
if(cross)
    reject_target("${keys}" "${limited}" "${exempt_keys}"
        "Inconsistent AOSAR_DEM_DTC_SETTING_EXEMPT_MASK")
endif()
change("${keys}" "${limited}" "${exempt_keys}")
accept_config()
foreach(mask IN ITEMS 0u 1u 3u 4u 0x100000002ULL)
    reject_change("${keys}" "${exempt}"
        "#define AOSAR_DEM_DTC_SETTING_EXEMPT_MASK ${mask}"
        "Invalid Dem setting exemptions")
endforeach()
if(cross)
    reject_target("${keys}" "${exempt_keys}" "${limited}"
        "Inconsistent AOSAR_DEM_DTC_SETTING_EXEMPT_MASK")
endif()
file(READ "${c}" original_classes)
change("${c}" "AOSAR_DEM_RESET, 3," "AOSAR_DEM_FREEZE, 3,")
change("${c}" "{ { AOSAR_DEM_FREEZE," "{ { AOSAR_DEM_RESET,")

# The same ECU changes storage strategy and CAN format without a clean build.
change("${block}" "${shutdown}" "${first}")
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
accept_config()
run_dem(OFF)
check_conditions(OFF)
check_uds_changes(local)

# Primary notifications without event callbacks. Use a partial Dcm mask.
file(READ "${dtc}" before_rows)
file(READ "${keys}" before_keys)
set(api "${ecu}/include/Dem_Externals.h")
configure_file("${fixture}/Dem_Externals.h" "${api}" COPYONLY)
set(count "#define AOSAR_DEM_DTC_CHANGE_COUNT 2u")
change("${keys}" "${combine}" "${combine}\n${count}")
change("${dtc}" "3u, 0xffu" "3u, 0x0fu")
accept_config()
run_dem(OFF)
foreach(n IN ITEMS 0u 65536u)
    reject_change("${keys}" "${count}"
        "#define AOSAR_DEM_DTC_CHANGE_COUNT ${n}"
        "Invalid Dem DTC change count")
endforeach()
accept_config()
if(cross)
    reject_target("${keys}" "${count}" ""
        "Inconsistent AOSAR_DEM_DTC_CHANGE_COUNT")
endif()
file(READ "${api}" callback_header)
change("${api}" "Log_DemTriggerOnDTCStatus }" "}")
reject(native aosar_dem "Invalid Dem DTC change callbacks")
write_input("${api}" "${callback_header}")
change("${api}" "Log_DemTriggerOnDTCStatus }" "0 }")
change("${api}" "#define DEM_EXTERNALS_H"
    "#define DEM_EXTERNALS_H\n#define TEST_NULL_DTC_CHANGE")
run_dem(OFF)
write_input("${api}" "${callback_header}")
change("${dtc}" "{ 2u, 1u, 1u }," "")
change("${keys}" "AOSAR_DEM_EVENT_DTC_COUNT 5u" "AOSAR_DEM_EVENT_DTC_COUNT 4u")
change("${keys}" "${combine}" "#define AOSAR_DEM_COMBINE_ON_STORAGE STD_OFF")
accept_config()
run_dem(OFF)
file(REMOVE "${api}")
write_input("${dtc}" "${before_rows}")
write_input("${keys}" "${before_keys}")
write_input("${c}" "${original_classes}")
change("${keys}" "${exempt_keys}" "${combine}")
accept_config()
reject_change("${dtc}" "1u, 3u };" "1u, 1u };" "${bad}")
reject_change("${dtc}" "1u, 3u };" "1u, 4u };" "${bad}")
reject_change("${dtc}" "0x12345678u" "0x12345679u" "${bad}")
reject_change("${block}" "NVM_RECORD 73u" "NVM_RECORD 72u"
    "Invalid Dem status storage")
accept_config()
run_dem(OFF)
run_dem(ON)

# Store counter and timer threshold crossings in different DTCs.
file(READ "${c}" saved_c)
file(READ "${h}" saved_h)
file(READ "${dtc}" saved_dtc)
enable_fdc()
change("${dtc}" "1u, 3u };" "0u, 1u };")
accept_config()
reject_change("${h}" "TIME_FDC STD_ON" "TIME_FDC STD_OFF"
    "Invalid Dem time FDC")
if(cross)
    reject_target("${ecu}/include/events.h" "    sint16 FdcThreshold;"
        "    uint16 FdcThreshold;" "Invalid Dem counter FDC")
endif()
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 4" "${bad}")
reject_change("${c}" "1500u, 2000u" "1500u, 2501u" "${bad}")
reject_change("${c}" "1500u, 2000u" "1500u, 999u" "${bad}")
reject_change("${c}" "1500u, 2000u" "1500u, 0u" "${bad}")
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 0" "${bad}")
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, -1" "${bad}")
reject_change("${c}" "TRUE, 0 }" "TRUE, 1 }" "${bad}")
reject_change("${dtc}" "ON_FDC_THRESHOLD" "ON_TEST_FAILED" "${bad}")
change("${c}" "1500u, 2000u" "1500u, 1000u")
accept_config()
change("${c}" "1500u, 1000u" "1500u, 2000u")
accept_config()
run_dem(OFF)
# Cross the bitmap boundary, then move the last owner to the largest
# representable class index. A nonzero threshold needs a live FDC owner.
file(READ "${c}" before_segments)
set(events "${ecu}/include/events.h")
file(READ "${events}" single_class)
set(row "AOSAR_DEM_FREEZE, 3600000000u, 1500u")
foreach(last IN ITEMS 256 65534)
    math(EXPR size "${last} + 1")
    if(last EQUAL 256)
        set(left 255)
    else()
        set(left 256)
    endif()
    change("${events}" "CLASS_COUNT      1u" "CLASS_COUNT      ${size}u")
    change("${c}" "11u, 0u, AOSAR" "11u, ${left}u, AOSAR")
    change("${c}" "13u, 0u, AOSAR" "13u, ${last}u, AOSAR")
    file(READ "${c}" current)
    string(REGEX REPLACE "Classes\\[AOSAR_DEM_TIME_CLASS_COUNT\\] = .*"
        "Classes[AOSAR_DEM_TIME_CLASS_COUNT] = {\n" start "${current}")
    string(CONCAT rows "    [${left}] = { ${row}, 1000u },\n"
        "    [${last}] = { ${row}, 3600000000u }\n};\n"
        "#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */\n")
    write_input("${c}" "${start}${rows}")
    accept_config()
    reject_change("${c}" "1500u, 1000u" "1500u, 999u" "${bad}")
    reject_change("${c}" "1500u, 3600000000u" "1500u, 3600000001u" "${bad}")
    if(last EQUAL 65534)
        foreach(unused IN ITEMS 0 255 65533)
            reject_change("${c}" "[256] =" "[${unused}] = { ${row}, 1000u },
    [256] =" "${bad}")
        endforeach()
    endif()
    accept_config()
    write_input("${events}" "${single_class}")
    write_input("${c}" "${before_segments}")
endforeach()
# A deferred DTC can omit the threshold. One FDC user of a shared
# class suffices, even when its other event uses a different memory.
change("${block}" "${first}" "${shutdown}")
change("${dtc}" "13u, 3u, 2u" "13u, 3u, 3u")
change("${c}" "-1, TRUE, 2" "-1, TRUE, 0")
accept_config()
reject_change("${dtc}" "11u, 2u, 0u" "11u, 2u, 3u" "${bad}")
reject_change("${c}" "1500u, 2000u" "1500u, 999u" "${bad}")
accept_config()
change("${block}" "${shutdown}" "${first}")
write_input("${c}" "${saved_c}")
write_input("${h}" "${saved_h}")
write_input("${dtc}" "${saved_dtc}")

# Status ownership still needs a backend when no counters are persistent.
change("${c}" "-1, TRUE }" "-1, FALSE }")
change("${c}" "TRUE }\n    };" "FALSE }\n    };")
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "NVM_RECORD 73u" "NVM_RECORD 61u")
accept_config()
run_dem(OFF)

# Keep the severity-only layout without functional units.
change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
    "#define AOSAR_DEMDTC_CFG_H\n#define AOSAR_DEM_SEVERITY_NO_SEVERITY 0u")
change("${keys}" "} Aosar_DemDtcType;"
    " uint8 Severity;\n boolean HasSeverity;\n} Aosar_DemDtcType;")
change("${dtc}" "0x123456u, 0u }" "0x123456u, 0u, 0x80u, TRUE }")
change("${dtc}" "0x100u, 0u }" "0x100u, 0u, 0u, FALSE }")
change("${dtc}" "0xfffffeu, 0u }" "0xfffffeu, 0u, 0x20u, TRUE }")
change("${dtc}" "0x123456u, 1u }" "0x123456u, 1u, 0x40u, TRUE }")
change("${dtc}" "0x123457u," ".Value = 0x123457u, .AttributesIndex =")
run_dem(OFF)
reject_change("${dtc}" "0x80u, TRUE }" "0x60u, TRUE }" "${bad}")
accept_config()

# The full generated table uses independent presence flags. An absent
# field must not expose its backing byte. Retain a configured unit zero.
change("${keys}" "#define AOSAR_DEM_SEVERITY_NO_SEVERITY 0u"
    "#define AOSAR_DEM_SEVERITY_NO_SEVERITY 0u\n#define AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY 0x80u")
change("${keys}" "boolean HasSeverity;"
    "uint8 FunctionalUnit;\n boolean HasSeverity;\n boolean HasFunctionalUnit;")
change("${dtc}" "0x80u, TRUE }" "0x80u, 17u, TRUE, TRUE }")
change("${dtc}" "0x20u, TRUE }" "0x20u, 255u, TRUE, TRUE }")
change("${dtc}" "0x40u, TRUE }" "0x40u, 0u, TRUE, TRUE }")
change("${dtc}" "0x100u, 0u, 0u, FALSE }" "0x100u, 0u, 0x80u, 9u, FALSE, FALSE }")
change("${dtc}" ".Value = 0x123457u,"
    ".Value = 0x123457u, .FunctionalUnit = 33u, .HasFunctionalUnit = TRUE,")
run_dem(ON)
accept_config()
if(cross)
    reject_target("${keys}" "uint8 FunctionalUnit;" "uint16 FunctionalUnit;"
        "Invalid Dem functional unit types")
    reject_target("${keys}" "#define AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY 0x80u"
        "" "Inconsistent AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY")
endif()
change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
    ".CanId = 0x321u")
run_dem(OFF)

# Reproduce both bus profiles from the configurator. Leave nonzero
# backing bytes in absent columns so accidental reads are observable.
file(READ "${keys}" full_keys)
file(READ "${dtc}" full_rows)
foreach(bus IN ITEMS can fd)
    foreach(profile IN ITEMS unit severity none zero swap catalog)
        write_input("${keys}" "${full_keys}")
        write_input("${dtc}" "${full_rows}")
        set(flags "")
        if(profile STREQUAL "catalog")
            # Only an unmapped user DTC carries the maintenance bit.
            change("${dtc}" "0x20u, 255u" "0x40u, 255u")
            change("${dtc}" ".Value = 0x123457u,"
                ".Value = 0x123457u, .Severity = 0x20u, .HasSeverity = TRUE,")
            set(flags "#define TEST_CATALOG_SEVERITY")
        elseif(profile STREQUAL "swap")
            change("${dtc}" "0x80u, 17u" "0x80u, 254u")
            change("${dtc}" "0x20u, 255u" "0x20u, 1u")
            change("${dtc}" "0x40u, 0u" "0x40u, 2u")
            set(flags "#define TEST_ALT_UNITS")
        elseif(profile STREQUAL "zero")
            foreach(level IN ITEMS 0x80u 0x20u 0x40u)
                change("${dtc}" "u, ${level}, " "u, 0u, ")
            endforeach()
            set(flags "#define TEST_ZERO_SEVERITY")
        else()
            set(level TRUE)
            set(unit TRUE)
            if(NOT profile STREQUAL "severity")
                set(level FALSE)
                set(flags "#define TEST_ZERO_SEVERITY")
            endif()
            if(NOT profile STREQUAL "unit")
                set(unit FALSE)
                string(APPEND flags "\n#define TEST_NO_UNITS")
                change("${dtc}" "HasFunctionalUnit = TRUE"
                    "HasFunctionalUnit = FALSE")
            endif()
            change("${dtc}" ", TRUE, TRUE }" ", ${level}, ${unit} }")
        endif()
        change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
            "#define AOSAR_DEMDTC_CFG_H\n${flags}")
        run_dem(OFF)
    endforeach()
    if(bus STREQUAL "can")
        change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
            ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
    endif()
endforeach()
write_input("${keys}" "${full_keys}")
write_input("${dtc}" "${full_rows}")

# Put the mapped user code last, following an unmapped code. Exercise
# the 16-bit end sentinel with just five links and bounded row batches.
expand_dtcs(1200000 "{ 0xfffffeu," ", 0u, 0u, FALSE, FALSE")
change("${dtc}" "13u, 3u, 2u" "13u, 3u, 65532u")
change("${dtc}" "65535u, 6u, 3u" "65535u, 6u, 65534u")
change("${dtc}" "{ 1u, 3u };" "{ 1u, 65534u };")
change("${dtc}" "{ 0x123456u, 1u, 0x40u, 0u, TRUE, TRUE },"
    "{ 0x123455u, 1u, 0u, 33u, FALSE, TRUE },")
string(CONCAT old_user ".Value = 0x123457u, .FunctionalUnit = 33u, "
    ".HasFunctionalUnit = TRUE,")
string(CONCAT last_user ".Value = 0x123456u, .FunctionalUnit = 254u, "
    ".Severity = 0x40u, .HasSeverity = TRUE,")
change("${dtc}" "${old_user}" "${last_user}")
run_dem(OFF)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
    ".CanId = 0x321u")
run_dem(OFF)

# Give the user timer and the two primary counters unit FDC steps.
file(READ "${c}" before_limits)
change("${c}" "2500u, 1500u" "127000u, 1500u")
change("${c}" "65535u, AOSAR_DEM_NO_CLASS" "65535u, 0u")
change("${c}" "AOSAR_DEM_STANDARD_REPORTING, AOSAR_DEM_MONITOR_INTERNAL"
    "AOSAR_DEM_STANDARD_REPORTING, AOSAR_DEM_TIME_BASED")
change("${c}" "3, -2, 1u, 1u, TRUE, 0, TRUE, -1"
    "127, -128, 1u, 1u, FALSE, 0, FALSE, 0")
foreach(size IN ITEMS sparse compact)
    if(size STREQUAL "compact")
        write_input("${keys}" "${full_keys}")
        write_input("${dtc}" "${full_rows}")
    endif()
    change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
        "#define AOSAR_DEMDTC_CFG_H\n#define TEST_FDC_LIMITS")
    run_dem(OFF)
    change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
        ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
    run_dem(OFF)
    change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
        ".CanId = 0x321u")
endforeach()
write_input("${c}" "${before_limits}")

# Monitor-internal event 2 shares a DTC with a counter. The same code
# in the user memory uses a second callback after an unbound monitor.
write_input("${keys}" "${full_keys}")
set(externals "${ecu}/include/Dem_Externals.h")
configure_file("${fixture}/Dem_Externals.h" "${externals}" COPYONLY)
file(READ "${h}" before_readers)
string(CONCAT second "2u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING,"
    "\n      AOSAR_DEM_")
change("${c}" "${second}COUNTER_BASED" "${second}MONITOR_INTERNAL")
change("${c}" "65535u, AOSAR_DEM_NO_CLASS" "65535u, 1u")
reject_config("${bad}")
set(readers "#define AOSAR_DEM_MONITOR_FDC_COUNT 2u")
change("${h}" "#define DEM_CFG_H" "#define DEM_CFG_H\n${readers}")
accept_config()
reject_change("${c}" "65535u, 1u" "65535u, 0u" "${bad}")
reject_change("${c}" "65535u, 1u" "65535u, 2u" "${bad}")
reject_change("${c}" "65535u, 1u" "65535u, AOSAR_DEM_NO_CLASS" "${bad}")
reject_change("${h}" "FDC_COUNT 2u" "FDC_COUNT 0u"
    "Invalid Dem monitor FDC count")
accept_config()
if(cross)
    reject_target("${h}" "${readers}" "#define AOSAR_DEM_MONITOR_FDC_COUNT 1u"
        "Inconsistent AOSAR_DEM_MONITOR_FDC_COUNT")
endif()
file(READ "${externals}" valid_readers)
change("${externals}" "App_DemGetFaultDetectionCounterService }" "}")
reject(native aosar_dem "Invalid Dem monitor FDC readers")
write_input("${externals}" "${valid_readers}")
change("${externals}" "App_DemGetFaultDetectionCounterService }" "0 }")
change("${externals}" "#define DEM_EXTERNALS_H"
    "#define DEM_EXTERNALS_H\n#define TEST_NULL_READER")
run_dem(OFF)
write_input("${externals}" "${valid_readers}")
run_dem(OFF)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
run_dem(OFF)
# Run the valid binding under DET without the unrelated status stop cases.
unset(suite)
run_dem(ON)

# Current FDC is opt-in. Repeat it in a combined record and reuse the
# same number in user memory with a different layout.
set(current "#define AOSAR_DEM_CURRENT_FDC STD_ON")
set(elements "#define AOSAR_DEM_EXTENDED_ELEMENT_COUNT 9u")
set(guard "#define AOSAR_DEMDTC_CFG_H")
reject_change("${keys}" "${guard}" "${guard}\n${current}"
    "Dem current FDC requires extended elements")
set(counts "#define AOSAR_DEM_CYCLE_COUNTERS STD_ON")
reject_change("${keys}" "${guard}" "${guard}\n${counts}"
    "Dem cycle counters require extended elements")
set(peaks "#define AOSAR_DEM_FDC_MAXIMA STD_ON")
reject_change("${keys}" "${guard}" "${guard}\n${peaks}"
    "Dem FDC maxima require extended elements")
change("${keys}" "${guard}" "${guard}\n${elements}")
# Counters alone do not require occurrence, external or FDC elements.
file(READ "${dtc}" internal_rows)
change("${keys}" "${guard}" "${guard}\n${counts}")
change("${dtc}" "{ 1u, 0x02u, 4u }" "{ 1u, 0x02u, 253u }")
accept_config()
reject_change("${dtc}" "0x02u, 253u" "0x02u, 254u" "${bad}")
set(tested "#define AOSAR_DEM_TESTED_CYCLES STD_ON")
change("${keys}" "${counts}" "${counts}\n${tested}")
change("${dtc}" "0x02u, 253u" "0x02u, 249u")
accept_config()
reject_change("${cycle}" "2u, 0u, 1u" "2u, 1u, 1u" "${bad}")
write_input("${dtc}" "${internal_rows}")
change("${keys}" "${counts}\n${tested}" "")
reject_change("${keys}" "${guard}" "${guard}\n${current}" "${bad}")
change("${dtc}" "{ 0u, 0x01u, 1u }" "{ 0u, 0x01u, 0u }")
change("${dtc}" "{ 1u, 0x02u, 3u }" "{ 1u, 0x02u, 0u }")
change("${dtc}" "{ 1u, 0x02u, 1u }" "{ 1u, 0x02u, 0u }")
change("${dtc}" "{ 3u, 0x02u, 3u }" "{ 3u, 0x02u, 0u }")
reject_config("${bad}")
change("${keys}" "${guard}" "${guard}\n${current}")
reject_change("${keys}" "CURRENT_FDC STD_ON" "CURRENT_FDC STD_OFF"
    "Invalid Dem current FDC switch")
accept_config()
if(cross)
    reject_target("${keys}" "${current}" ""
        "Inconsistent AOSAR_DEM_CURRENT_FDC")
endif()
run_dem(ON)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
    ".CanId = 0x321u")
run_dem(OFF)

# Both peaks next to repeated live FDC, plus peak-only records.
reject_change("${keys}" "${guard}" "${guard}\n${peaks}" "${bad}")
change("${keys}" "ELEMENT_COUNT 9u" "ELEMENT_COUNT 13u")
change("${dtc}" "{ 1u, 0x02u, 4u }" "{ 1u, 0x02u, 254u }")
change("${dtc}" "{ 1u, 0x02u, 2u }" "{ 1u, 0x02u, 255u }")
change("${dtc}" "{ 0u, 0x01u, 2u }"
    "{ 0u, 0x01u, 2u }, { 0u, 3u, 254u }, { 0u, 3u, 255u }")
change("${dtc}" "{ 3u, 0x02u, 2u }"
    "{ 3u, 0x02u, 2u }, { 3u, 3u, 254u }, { 3u, 3u, 255u }")
reject_config("${bad}")
change("${keys}" "${guard}" "${guard}\n${peaks}")
reject_change("${keys}" "FDC_MAXIMA STD_ON" "FDC_MAXIMA STD_OFF"
    "Invalid Dem FDC maxima switch")
reject_change("${dtc}" "0x02u, 254u" "0x02u, 253u" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "${peaks}" "" "Inconsistent AOSAR_DEM_FDC_MAXIMA")
endif()
run_dem(OFF)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
run_dem(ON)

# Two origins with 3 + 8 slots add 26 bytes to 59, then 14 for peaks.
reject_change("${block}" "NVM_STATE_VERSION 3u"
    "NVM_STATE_VERSION 23u\n#define AOSAR_DEM_NVM_FDC_BASE 9u"
    "Nonvolatile Dem FDC peaks require ordered entries")
string(CONCAT saved "NVM_STATE_VERSION 23u\n"
    "#define AOSAR_DEM_NVM_FDC_BASE 9u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 11u")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 128u")
change("${block}" "NVM_RECORD 61u" "NVM_RECORD 99u")
change("${block}" "#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u" "")
change("${block}" "NVM_STATE_VERSION 3u" "${saved}")
run_dem(ON)
accept_config()
write_input("${keys}" "${full_keys}")
write_input("${dtc}" "${full_rows}")
write_input("${h}" "${before_readers}")
write_input("${c}" "${before_limits}")
file(REMOVE "${externals}")

# Drop both optional bindings. A RAM-only event still has UDS state.
file(REMOVE "${block}" "${slots}" "${dtc}" "${keys}")
change("${policy}" "HAS_DTCS   STD_ON" "HAS_DTCS STD_OFF")
reject_config("Dem suppression requires DTC mapping")
change("${policy}" "${visible_switch}" "${cycle_guard}")
accept_config()
reject_change("${policy}" "${cycle_guard}" "${cycle_guard}\n${count}"
    "Dem DTC notifications require DTC mapping")
reject_change("${policy}" "HAS_DTCS STD_OFF" "HAS_DTCS STD_ON"
    "Missing Dem DTC table")
accept_config()
set(monitor_only ON)
change("${policy}" "${cycle_guard}"
    "${cycle_guard}\n#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON")
run_dem(OFF)
accept_config()
change("${policy}" "${cycle_guard}\n#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON"
    "${cycle_guard}")
file(READ "${cycle}" saved_cycles)
change("${policy}" "${cycle_guard}" "${storage}")
file(APPEND "${cycle}"
    "\nconst uint32 Aosar_DemStorageMasks[7] = { 0u, 0u, 0u, 0u, 0u, 0u, 1u };\n")
run_dem(OFF)
accept_config()
change("${policy}" "${storage}" "${cycle_guard}")
write_input("${cycle}" "${saved_cycles}")
check_conditions(OFF)
check_uds_changes(general)

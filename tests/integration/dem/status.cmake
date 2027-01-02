# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

set(status ON)
include("${CMAKE_CURRENT_LIST_DIR}/fixture.cmake")

foreach(module IN ITEMS DemCycle DemDtc)
    configure_file("${fixture}/Aosar_${module}_Cfg.c"
        "${ecu}/src/Aosar_${module}_Cfg.c" COPYONLY)
    configure_file("${fixture}/Aosar_${module}_Cfg.h"
        "${ecu}/include/Aosar_${module}_Cfg.h" COPYONLY)
endforeach()
set(cycle "${ecu}/src/Aosar_DemCycle_Cfg.c")
set(dtc "${ecu}/src/Aosar_DemDtc_Cfg.c")
set(keys "${ecu}/include/Aosar_DemDtc_Cfg.h")
set(policy "${ecu}/include/Aosar_DemCycle_Cfg.h")
set(cycle_guard "#define AOSAR_DEMCYCLE_CFG_H")
set(suppression "#define AOSAR_DEM_DTC_SUPPRESSION STD_ON")
set(visible_switch "${cycle_guard}\n${suppression}")
file(READ "${keys}" layout)
string(REGEX REPLACE "  +" " " layout "${layout}")
file(WRITE "${keys}" "${layout}")
change("${block}" "NVM_BYTES 32u" "NVM_BYTES 80u")
string(CONCAT prefix "#define AOSAR_DEM_NVM_CYCLES 3u\n"
    "#define AOSAR_DEM_NVM_EVENTS 7u\n"
    "extern const uint32 Aosar_DemNvMLayoutId;")
string(CONCAT shutdown "#define AOSAR_DEM_NVM_RECORD 71u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 2u")
string(CONCAT first "#define AOSAR_DEM_NVM_RECORD 73u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 3u\n"
    "#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u")
change("${block}" "#define AOSAR_DEM_NVM_RECORD 26u"
    "${prefix}\n${shutdown}")
file(APPEND "${slots}"
    "\nconst uint32 Aosar_DemNvMLayoutId = AOSAR_DEM_NVM_CONFIG;\n")

# A volatile availability switch adds no byte to the ordered block.
function(ordered_availability det)
    set(header "${ecu}/include/Aosar_DemCycle_Cfg.h")
    file(READ "${header}" old_policy)
    set(flag "#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON")
    change("${header}" "${cycle_guard}" "${cycle_guard}\n${flag}")
    run_dem(${det})
    accept_config()
    if(NOT det)
        string(CONCAT initially "${flag}\n#include \"Std_Types.h\"\n"
            "#define AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT 1u\n"
            "extern const uint16 Aosar_DemInitialUnavailableIndices[1];")
        reject_change("${header}" "${flag}" "${initially}"
            "Ordered Dem availability requires initially available events")
    endif()
    write_input("${header}" "${old_policy}")
    accept_config()
endfunction()

function(enable_fdc)
    string(CONCAT fdc "#define DEM_CFG_H\n"
        "#define AOSAR_DEM_COUNTER_FDC STD_ON\n"
        "#define AOSAR_DEM_TIME_FDC STD_ON")
    change("${h}" "#define DEM_CFG_H" "${fdc}")
    change("${c}" "-1, TRUE }" "-1, TRUE, 2 }")
    change("${c}" "TRUE }\n    };" "TRUE, 0 }\n    };")
    change("${c}" "2500u, 1500u" "2500u, 1500u, 2000u")
    change("${dtc}" "ON_TEST_FAILED" "ON_FDC_THRESHOLD")
endfunction()

# Fill a five-code table to the uint16 limit with sorted unmapped codes.
# Batch the rows to avoid repeatedly copying the entire prefix.
function(expand_dtcs first_row before fields)
    change("${keys}" "AOSAR_DEM_DTC_COUNT 5u" "AOSAR_DEM_DTC_COUNT 65535u")
    math(EXPR last "${first_row} + 65529")
    set(rows "")
    foreach(base RANGE ${first_row} ${last} 256)
        math(EXPR stop "${base} + 255")
        if(stop GREATER last)
            set(stop ${last})
        endif()
        set(batch "")
        foreach(code RANGE ${base} ${stop})
            string(APPEND batch "{ ${code}u, 0u${fields} },\n")
        endforeach()
        string(APPEND rows "${batch}")
    endforeach()
    change("${dtc}" "${before}" "${rows}${before}")
endfunction()

# One mapped monitor-data source per subscribing DTC, sorted by DTC.
function(enable_monitor_data count rows order)
    string(CONCAT flags "${cycle_guard}\n#include \"Std_Types.h\"\n"
        "#define AOSAR_DEM_MONITOR_DATA_COUNT ${count}u\n"
        "#define AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN ${order}\n"
        "extern const uint16 Aosar_DemMonitorDataIndices[${count}];")
    change("${policy}" "${cycle_guard}" "${flags}")
    file(READ "${cycle}" rules)
    string(CONCAT sources "\nconst uint16 Aosar_DemMonitorDataIndices"
        "[${count}] = { ${rows} };\n")
    write_input("${cycle}" "${rules}${sources}")
    foreach(id IN ITEMS 2 13)
        set(key "{ ${id}u, 0u, AOSAR_DEM_KIND_BSW, ")
        change("${c}" "${key}AOSAR_DEM_STANDARD_REPORTING"
            "${key}AOSAR_DEM_WITH_MONITOR_DATA")
    endforeach()
    change("${c}" "AOSAR_DEM_STANDARD_REPORTING, AOSAR_DEM_MONITOR_INTERNAL"
        "AOSAR_DEM_WITH_MONITOR_DATA, AOSAR_DEM_MONITOR_INTERNAL")
endfunction()

# Two equally ranked codes compete with a higher-priority arrival.
function(set_priorities)
    change("${keys}" "ATTRIBUTE_COUNT 2u" "ATTRIBUTE_COUNT 3u")
    change("${dtc}" "{ 0u, 1u }," "{ 0u, 255u },")
    change("${dtc}" "{ 1u, 255u } };" "{ 1u, 255u }, { 0u, 1u } };")
    change("${dtc}" "0xfffffeu, 0u" "0xfffffeu, 2u")
endfunction()

set(clear_unmapped "#define AOSAR_DEM_CLEAR_UNMAPPED_EVENTS STD_ON")

# One condition per event-to-DTC mapping. Both origins reuse one DTC.
function(check_clear_allowed det)
    file(READ "${dtc}" old_rows)
    file(READ "${keys}" old_header)
    set(api "${ecu}/include/Dem_Externals.h")
    configure_file("${fixture}/Dem_Externals.h" "${api}" COPYONLY)
    set(total "#define AOSAR_DEM_CLEAR_ALLOWED_COUNT 5u")
    set(type "const uint16 Aosar_DemClearAllowedIndices[5]")
    set(guard "#include \"Std_Types.h\"")
    set(indices "0u, 1u, 2u, 3u, 4u")
    set(defs "${guard}\n${clear_unmapped}\n${total}\nextern ${type};")
    if(det)
        string(APPEND defs "\n#define AOSAR_DEM_CLEAR_NOTIFY_COUNT 2u"
            "\n#define AOSAR_DEM_CLEAR_START_COUNT 1u")
    endif()
    change("${keys}" "${guard}" "${defs}")
    write_input("${dtc}" "${old_rows}\n${type} = { ${indices} };\n")
    accept_config()
    run_dem(${det})
    if(NOT det)
        foreach(n IN ITEMS 0u 4u 6u)
            reject_change("${keys}" "${total}"
                "#define AOSAR_DEM_CLEAR_ALLOWED_COUNT ${n}"
                "Invalid Dem clear permission count")
        endforeach()
        foreach(tail IN ITEMS 3u 5u)
            reject_change("${dtc}" "${indices}"
                "0u, 1u, 2u, 3u, ${tail}" "Invalid native Dem configuration")
        endforeach()
        accept_config()
        if(cross)
            reject_target("${keys}" "${total}" ""
                "Inconsistent AOSAR_DEM_CLEAR_ALLOWED_COUNT")
            reject_target("${keys}" "extern ${type};"
                "extern const uint32 Aosar_DemClearAllowedIndices[5];"
                "Invalid Dem clear permission index type")
        endif()
        file(READ "${api}" header)
        change("${api}" "App_DemClearEventAllowedService }" "}")
        reject(native aosar_dem "Invalid Dem clear permission callbacks")
        write_input("${api}" "${header}")
        change("${api}" "App_DemClearEventAllowedService }" "0 }")
        change("${api}" "#define DEM_EXTERNALS_H"
            "#define DEM_EXTERNALS_H\n#define TEST_NULL_ALLOWED")
        run_dem(OFF)
    endif()
    file(REMOVE "${api}")
    write_input("${keys}" "${old_header}")
    write_input("${dtc}" "${old_rows}")
    accept_config()
endfunction()

# The general data adapter pairs with each bound member, not each DTC.
function(check_general_data det negative count table rows)
    file(READ "${policy}" old_policy)
    set(support "#define AOSAR_DEM_GENERAL_INTERFACE_SUPPORT STD_ON")
    set(general "#define AOSAR_DEM_GENERAL_DATA_CHANGE STD_ON")
    change("${policy}" "${cycle_guard}" "${cycle_guard}\n${support}")
    change("${keys}" "${count}" "${count}\n${general}")
    accept_config()
    run_dem(${det})
    if(negative)
        reject_change("${policy}" "${support}" ""
            "Dem general data notification requires general interface support")
        reject_change("${keys}" "${count}" ""
            "Dem general data notification requires event bindings")
        reject_change("${keys}" "${general}"
            "#define AOSAR_DEM_GENERAL_DATA_CHANGE STD_OFF"
            "Invalid Dem general data notification")
        accept_config()
        if(cross)
            reject_target("${keys}" "${general}" ""
                "Inconsistent AOSAR_DEM_GENERAL_DATA_CHANGE")
        endif()
        set(api "${ecu}/include/Dem_Externals.h")
        file(READ "${api}" header)
        change("${api}" "CALLBACK App_GeneralEventDataChanged" "CALLBACK 0")
        change("${api}" "#define DEM_EXTERNALS_H"
            "#define DEM_EXTERNALS_H\n#define TEST_NULL_DATA_CHANGE")
        run_dem(OFF)
        write_input("${api}" "${header}")

        # Omit the first member and the independent bus event.
        change("${keys}" "${count}"
            "#define AOSAR_DEM_DATA_CHANGE_COUNT 2u\n#define TEST_SPARSE_DATA")
        set(pair "const uint16 Aosar_DemDataChangeIndices[2]")
        change("${keys}" "${table}" "${pair}")
        change("${dtc}" "${table}" "${pair}")
        change("${dtc}" "${rows}" "1u, 4u")
        accept_config()
        run_dem(OFF)
    endif()
    write_input("${policy}" "${old_policy}")
endfunction()

# Sparse event-to-DTC rows. The user event has ID 65535 and event index 6.
function(check_data_changes det negative)
    file(READ "${keys}" old_header)
    file(READ "${dtc}" old_rows)
    set(types "#include \"Std_Types.h\"")
    set(count "#define AOSAR_DEM_DATA_CHANGE_COUNT 4u")
    set(table "const uint16 Aosar_DemDataChangeIndices[4]")
    set(rows "0u, 1u, 2u, 4u")
    change("${keys}" "${types}" "${types}\n${count}\nextern ${table};")
    write_input("${dtc}" "${old_rows}\n${table} = { ${rows} };\n")
    accept_config()
    run_dem(${det})
    if(negative)
        foreach(n IN ITEMS 0u 3u 6u)
            reject_change("${keys}" "${count}"
                "#define AOSAR_DEM_DATA_CHANGE_COUNT ${n}"
                "Invalid Dem data change count")
        endforeach()
        foreach(tail IN ITEMS 2u 5u)
            reject_change("${dtc}" "${rows}" "0u, 1u, 2u, ${tail}"
                "Invalid native Dem configuration")
        endforeach()
        accept_config()
        if(cross)
            reject_target("${keys}" "${count}" ""
                "Inconsistent AOSAR_DEM_DATA_CHANGE_COUNT")
            reject_target("${keys}" "extern ${table};"
                "extern const uint32 Aosar_DemDataChangeIndices[4];"
                "Invalid Dem data change index type")
        endif()
        set(api "${ecu}/include/Dem_Externals.h")
        file(READ "${api}" header)
        change("${api}" "Service_DemTriggerOnEventData }" "}")
        reject(native aosar_dem "Invalid Dem data change callbacks")
        write_input("${api}" "${header}")
        change("${api}" "Service_DemTriggerOnEventData }" "0 }")
        change("${api}" "#define DEM_EXTERNALS_H"
            "#define DEM_EXTERNALS_H\n#define TEST_NULL_DATA_CHANGE")
        run_dem(OFF)
        write_input("${api}" "${header}")
    endif()
    check_general_data(${det} ${negative} "${count}" "${table}" "${rows}")
    write_input("${keys}" "${old_header}")
    write_input("${dtc}" "${old_rows}")
    accept_config()
endfunction()

# Keep callbacks outside the checker and verify both independent switches.
function(check_uds_changes kind)
    file(READ "${policy}" old_policy)
    file(READ "${cycle}" old_cycle)
    set(api "${ecu}/include/Dem_Externals.h")
    configure_file("${fixture}/Dem_Externals.h" "${api}" COPYONLY)
    set(general "#define AOSAR_DEM_GENERAL_UDS_CHANGE STD_ON")
    set(changes "#define AOSAR_DEM_UDS_CHANGE_COUNT 3u")
    set(anchor "extern const uint32 Aosar_DemCycleLayoutId;")
    if(NOT kind STREQUAL "local")
        change("${policy}" "${anchor}" "${anchor}\n${general}")
    endif()
    if(NOT kind STREQUAL "general")
        set(indices "0u, 0u, 6u")
        string(CONCAT extra "${anchor}\n${changes}\n"
            "extern const uint16 Aosar_DemUdsChangeIndices[3];")
        change("${policy}" "${anchor}" "${extra}")
        string(CONCAT updated "${old_cycle}\n"
            "const uint16 Aosar_DemUdsChangeIndices[3] = { ${indices} };\n")
        write_input("${cycle}" "${updated}")
    endif()
    if(NOT monitor_only)
        # Observe the same commits from both event and DTC listeners.
        file(READ "${keys}" old_dtc_header)
        set(guard "#define AOSAR_DEMDTC_CFG_H")
        change("${keys}" "${guard}"
            "${guard}\n#define AOSAR_DEM_DTC_CHANGE_COUNT 2u")
        accept_config()
        run_dem(OFF)
        if(kind STREQUAL "both")
            # Two consecutive gaps precede the last mapped event.
            file(READ "${c}" old_events)
            change("${c}" "AOSAR_DEM_WITH_MONITOR_DATA"
                "AOSAR_DEM_STANDARD_REPORTING")
            change("${keys}" "${guard}" "${guard}\n${clear_unmapped}")
            accept_config()
            run_dem(OFF)
            write_input("${c}" "${old_events}")
        endif()
        write_input("${keys}" "${old_dtc_header}")
    endif()
    accept_config()
    if(kind STREQUAL "both")
        run_dem(ON)
        reject_change("${policy}" "${general}"
            "#define AOSAR_DEM_GENERAL_UDS_CHANGE STD_OFF"
            "Invalid Dem general UDS notification")
        reject_change("${policy}" "${changes}"
            "#define AOSAR_DEM_UDS_CHANGE_COUNT 2u"
            "Invalid Dem UDS change count")
        reject_change("${cycle}" "${indices}" "1u, 0u, 6u" "${bad}")
        reject_change("${cycle}" "${indices}" "0u, 0u, 7u" "${bad}")
        accept_config()
        if(cross)
            reject_target("${policy}" "${changes}" ""
                "Inconsistent AOSAR_DEM_UDS_CHANGE_COUNT")
            reject_target("${policy}" "${general}" ""
                "Inconsistent AOSAR_DEM_GENERAL_UDS_CHANGE")
        endif()
        file(READ "${api}" valid_api)
        change("${api}" "Service_DemTriggerOnEventUdsStatus }" "}")
        reject(native aosar_dem "Invalid Dem UDS change callbacks")
        foreach(binding IN ITEMS general local)
            write_input("${api}" "${valid_api}")
            change("${api}" "#define DEM_EXTERNALS_H"
                "#define DEM_EXTERNALS_H\n#define TEST_NULL_UDS")
            if(binding STREQUAL "general")
                change("${api}" "CALLBACK App_DemGeneralTriggerOnEventUdsStatus"
                    "CALLBACK 0")
            else()
                change("${api}" "Service_DemTriggerOnEventUdsStatus }" "0 }")
            endif()
            run_dem(OFF)
        endforeach()
    else()
        run_dem(OFF)
    endif()
    file(REMOVE "${api}")
    write_input("${cycle}" "${old_cycle}")
    write_input("${policy}" "${old_policy}")
    accept_config()
endfunction()

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
# The copied ECU owns no state block. Its destination can be smaller
# than the number of mapped codes, with no assumed restart ordering.
file(REMOVE "${block}" "${slots}")
set_priorities()
set(elements AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
    "#define AOSAR_DEMDTC_CFG_H\n#define ${elements} 266u")
# Exercise the full 255-byte record without adding any stored state.
set(last "{ 2u, 0xefu, 4u },")
string(REPEAT "${last}\n" 255 maximum)
change("${dtc}" "${last}"
    "{ 2u, 0x90u, 4u }, { 2u, 0x9fu, 4u }, ${maximum}")
set(user "{ 3u, 0xfeu, 4u }")
change("${dtc}" "{ 3u, 0x02u, 2u }" "{ 3u, 0x02u, 2u }, ${user}")
change("${dtc}" "16u, 0xffu" "1u, 0xffu")
set(bad "Invalid native Dem configuration")
run_dem(OFF)
configure_cross()
accept_config()
check_clear_allowed(OFF)

# Event table rows 0 and 1 share a primary DTC. Row 6 uses the same
# number in user memory and requires both low bits.
function(storage_conditions det last count)
    foreach(input IN ITEMS policy cycle dtc h c)
        file(READ "${${input}}" saved_${input})
    endforeach()
    configure_file("${fixture}/Dem_Externals.h"
        "${ecu}/include/Dem_Externals.h" COPYONLY)
    set(total "#define AOSAR_DEM_STORAGE_CONDITION_COUNT ${count}u")
    set(initial "#define AOSAR_DEM_STORAGE_INITIAL_MASK ${last}")
    set(rows "Aosar_DemStorageMasks")
    string(CONCAT flags "${cycle_guard}\n#include \"Std_Types.h\"\n"
        "${total}\n${initial}\nextern const uint32 ${rows}[7];\n"
        "#define AOSAR_DEM_ENABLE_CONDITION_COUNT 1u\n"
        "#define AOSAR_DEM_ENABLE_INITIAL_MASK 1u\n"
        "extern const uint32 Aosar_DemEnableMasks[7];\n"
        "#define AOSAR_DEM_INIT_MONITOR_COUNT 1u\n"
        "extern const uint16 Aosar_DemInitMonitorIndices[1];")
    change("${policy}" "${cycle_guard}" "${flags}")
    file(APPEND "${cycle}"
        "\nconst uint16 Aosar_DemInitMonitorIndices[1] = { 6u };\n"
        "const uint32 Aosar_DemEnableMasks[7] = { 1u, 0u, 0u, 0u, 0u, 0u, 0u };\n"
        "const uint32 ${rows}[7] = { 1u, ${last}, 2u, 0u, 0u, 0u, 3u };\n")
    if(det)
        change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
            ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
        enable_fdc()
    endif()
    run_dem(${det})
    accept_config()
    if(det)
        reject_change("${cycle}" "1u, ${last}, 2u" "1u, 8u, 2u" "${bad}")
        change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
            ".CanId = 0x321u")
    else()
        reject_change("${policy}" "${initial}" "" "Incomplete Dem storage conditions")
        foreach(n IN ITEMS 0 33)
            reject_change("${policy}" "${total}"
                "#define AOSAR_DEM_STORAGE_CONDITION_COUNT ${n}u"
                "Invalid Dem storage condition count")
        endforeach()
        reject_change("${policy}" "${initial}"
            "#define AOSAR_DEM_STORAGE_INITIAL_MASK 0x100000000ULL"
            "Invalid Dem storage masks")
        if(cross)
            reject_target("${policy}" "${initial}"
                "#define AOSAR_DEM_STORAGE_INITIAL_MASK 0u"
                "Inconsistent AOSAR_DEM_STORAGE_INITIAL_MASK")
            reject_target("${policy}" "extern const uint32 ${rows}[7];"
                "extern const uint16 ${rows}[7];" "Invalid Dem storage mask type")
        endif()
    endif()
    foreach(input IN ITEMS policy cycle dtc h c)
        write_input("${${input}}" "${saved_${input}}")
    endforeach()
    accept_config()
endfunction()
storage_conditions(OFF 0x80000000u 32)
storage_conditions(ON 4u 3)


# Availability changes run with volatile state, with or without
# permanent exclusions and explicit client suppression.
function(runtime_availability det)
    foreach(input IN ITEMS policy cycle keys dtc)
        file(READ "${${input}}" saved_${input})
    endforeach()
    configure_file("${fixture}/Dem_Externals.h"
        "${ecu}/include/Dem_Externals.h" COPYONLY)
    set(switch "#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON")
    set(count "#define AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT 2u")
    set(rows "Aosar_DemInitialUnavailableIndices")
    string(CONCAT flags "${cycle_guard}\n#include \"Std_Types.h\"\n"
        "${switch}\n${count}\nextern const uint16 ${rows}[2];\n"
        "#define AOSAR_DEM_GENERAL_UDS_CHANGE STD_ON\n"
        "#define AOSAR_DEM_INIT_MONITOR_COUNT 1u\n"
        "extern const uint16 Aosar_DemInitMonitorIndices[1];")
    change("${policy}" "${cycle_guard}" "${flags}")
    file(APPEND "${cycle}" "\nconst uint16 ${rows}[2] = { 1u, 6u };\n"
        "const uint16 Aosar_DemInitMonitorIndices[1] = { 6u };\n")
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    set(table "const uint16 Aosar_DemClearAllowedIndices[5]")
    string(CONCAT callbacks "${guard}\n#include \"Std_Types.h\"\n"
        "#define AOSAR_DEM_DTC_CHANGE_COUNT 2u\n"
        "#define AOSAR_DEM_CLEAR_ALLOWED_COUNT 5u\nextern ${table};")
    change("${keys}" "${guard}" "${callbacks}")
    file(APPEND "${dtc}" "\n${table} = { 0u, 1u, 2u, 3u, 4u };\n")
    run_dem(${det})
    accept_config()
    if(NOT det)
        reject_change("${policy}" "${switch}" ""
            "Initial event exclusions require runtime availability")
        reject_change("${policy}" "${switch}" "#define AOSAR_DEM_EVENT_AVAILABILITY STD_OFF"
            "Invalid Dem availability switch")
        foreach(pair IN ITEMS "1u, 1u" "6u, 1u" "1u, 7u")
            reject_change("${cycle}" "${rows}[2] = { 1u, 6u }"
                "${rows}[2] = { ${pair} }" "${bad}")
        endforeach()
        if(cross)
            reject_target("${policy}" "${count}"
                "#define AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT 3u"
                "Inconsistent AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT")
        endif()
    endif()
    foreach(input IN ITEMS policy cycle keys dtc)
        write_input("${${input}}" "${saved_${input}}")
    endforeach()
endfunction()

# Excluded EventIds have no active rows. The last user DTC loses every
# member, while the same numeric DTC in primary memory remains visible.
function(availability det)
    foreach(input IN ITEMS h c keys dtc)
        file(READ "${${input}}" saved_${input})
    endforeach()
    set(count "#define AOSAR_DEM_UNAVAILABLE_EVENT_COUNT 3u")
    set(ids "Aosar_DemUnavailableEvents")
    set(codes "Aosar_DemUnavailableDtcs")
    change("${h}" "#include \"events.h\""
        "#include \"events.h\"\n${count}\nextern const uint16 ${ids}[3];")
    file(APPEND "${c}" "\nconst uint16 ${ids}[3] = { 3u, 12u, 65533u };\n")
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    change("${keys}" "${guard}"
        "${guard}\n#include \"Std_Types.h\"\n#define AOSAR_DEM_UNAVAILABLE_DTC_COUNT 1u\nextern const uint16 ${codes}[1];")
    change("${dtc}" "0x123457u," "0xfffffeu,")
    file(APPEND "${dtc}" "\nconst uint16 ${codes}[1] = { 4u };\n")
    run_dem(${det})
    accept_config()
    runtime_availability(${det})
    if(NOT det)
        foreach(first IN ITEMS 0 1 12 14)
            reject_change("${c}" "3u, 12u, 65533u" "${first}u, 12u, 65533u" "${bad}")
        endforeach()
        foreach(index IN ITEMS 1 3 5)
            reject_change("${dtc}" "${codes}[1] = { 4u }"
                "${codes}[1] = { ${index}u }" "${bad}")
        endforeach()
        reject_change("${h}" "${count}" "#define AOSAR_DEM_UNAVAILABLE_EVENT_COUNT 2u"
            "Invalid Dem unavailable event count")
        reject_change("${h}" "${count}" ""
            "Unavailable Dem DTCs require DTCs and unavailable events")
        if(cross)
            reject_target("${h}" "${count}" "#define AOSAR_DEM_UNAVAILABLE_EVENT_COUNT 4u"
                "Inconsistent AOSAR_DEM_UNAVAILABLE_EVENT_COUNT")
            reject_target("${keys}" "extern const uint16 ${codes}[1];"
                "extern const uint32 ${codes}[1];" "Invalid Dem unavailable DTC type")
        endif()
    endif()
    foreach(input IN ITEMS h c keys dtc)
        write_input("${${input}}" "${saved_${input}}")
    endforeach()
    accept_config()
endfunction()
availability(OFF)

function(monitor_data)
    foreach(input IN ITEMS policy cycle dtc c)
        file(READ "${${input}}" old_${input})
    endforeach()
    enable_monitor_data(3 "1u, 3u, 4u" STD_OFF)
    set(anchor "extern const uint32 Aosar_DemCycleLayoutId;")
    string(CONCAT conditions "${anchor}\n"
        "#define AOSAR_DEM_ENABLE_CONDITION_COUNT 1u\n"
        "#define AOSAR_DEM_ENABLE_INITIAL_MASK 1u\n"
        "extern const uint32 Aosar_DemEnableMasks[AOSAR_DEM_EVENT_COUNT];")
    change("${policy}" "${anchor}" "${conditions}")
    file(APPEND "${cycle}" "const uint32 Aosar_DemEnableMasks[7] = "
        "{ 0u, 1u, 0u, 0u, 0u, 0u, 0u };\n")
    change("${dtc}" "1u, 0x02u, 3u" "1u, 0x02u, 244u")
    change("${dtc}" "1u, 0x02u, 4u" "1u, 0x02u, 245u")
    change("${dtc}" "1u, 0x02u, 1u" "1u, 0x02u, 244u")
    change("${dtc}" "${last}" "{ 2u, 0xefu, 245u },")
    change("${dtc}" "3u, 0x02u, 3u" "3u, 0x02u, 245u")
    change("${dtc}" "3u, 0x02u, 2u" "3u, 0x02u, 244u")
    run_dem(OFF)
    accept_config()
    foreach(rows IN ITEMS "0u, 3u, 4u" "1u, 4u, 3u" "1u, 3u, 5u")
        reject_change("${cycle}" "1u, 3u, 4u" "${rows}" "${bad}")
    endforeach()
    reject_change("${dtc}" "2u, 0xefu, 245u" "2u, 0xefu, 4u" "${bad}")
    reject_change("${dtc}" "0u, 0x01u, 2u" "0u, 0x01u, 244u" "${bad}")
    set(order "#define AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN")
    reject_change("${policy}" "${order} STD_OFF" ""
        "Incomplete Dem monitor data configuration")
    reject_change("${policy}" "${order} STD_OFF" "${order} 2u"
        "Invalid Dem monitor data byte order")
    if(cross)
        reject_target("${policy}" "${order} STD_OFF" "${order} STD_ON"
            "Inconsistent AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN")
        reject_target("${policy}" "extern const uint16 Aosar_DemMonitorDataIndices[3];"
            "extern const uint32 Aosar_DemMonitorDataIndices[3];"
            "Invalid Dem monitor data index type")
    endif()
    foreach(input IN ITEMS policy cycle dtc c)
        write_input("${${input}}" "${old_${input}}")
    endforeach()
    accept_config()
endfunction()
monitor_data()

# A sparse projection with two repeated IDs and a zero-valued user ID.
function(associated_ids)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    set(count "#define AOSAR_DEM_ASSOCIATED_ID_COUNT 3u")
    set(order "#define AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN")
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    set(type "const Aosar_DemAssociatedIdType Aosar_DemAssociatedIds[3]")
    set(rows "{ 1u, 0x1234u }, { 2u, 65535u }, { 3u, 0u }")
    change("${dtc}" "1u, 0x02u, 3u" "1u, 0x02u, 246u")
    change("${dtc}" "1u, 0x02u, 1u" "1u, 0x02u, 246u")
    change("${dtc}" "${last}" "{ 2u, 0xefu, 246u },")
    change("${dtc}" "${user}" "{ 3u, 0xfeu, 246u }")
    reject_config("${bad}")
    file(READ "${dtc}" elements_table)
    write_input("${dtc}" "${elements_table}\n${type} = { ${rows} };\n")
    change("${keys}" "${guard}" "${guard}\n${count}\n${order} STD_OFF")
    run_dem(OFF)
    accept_config()
    reject_change("${dtc}" "{ 2u, 65535u }" "{ 1u, 65535u }" "${bad}")
    reject_change("${dtc}" "{ 3u, 0u }" "{ 4u, 0u }" "${bad}")
    reject_change("${dtc}" "3u, 0xfeu, 246u" "3u, 0xfeu, 4u" "${bad}")
    reject_change("${dtc}" "0u, 0x01u, 2u" "0u, 0x01u, 246u" "${bad}")
    reject_change("${keys}" "${order} STD_OFF" ""
        "Incomplete Dem associated ID configuration")
    reject_change("${keys}" "${order} STD_OFF" "${order} 2u"
        "Invalid Dem associated ID byte order")
    if(cross)
        reject_target("${keys}" "${order} STD_OFF" "${order} STD_ON"
            "Inconsistent AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN")
        reject_target("${keys}" "uint16 Value;" "uint32 Value;"
            "Invalid Dem associated ID fields")
    endif()
    change("${keys}" "${order} STD_OFF" "${order} STD_ON")
    run_dem(OFF)
    accept_config()
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
    accept_config()
endfunction()
associated_ids()

# Only the DTCs with a significance element need an assigned value.
file(READ "${keys}" old_keys)
file(READ "${dtc}" old_table)
set(sig "#define AOSAR_DEM_SIGNIFICANCE STD_ON")
set(guard "#define AOSAR_DEMDTC_CFG_H")
reject_change("${keys}" "${guard}" "${guard}\n${sig}" "${bad}")
change("${dtc}" "0x02u, 3u" "0x02u, 248u")
reject_config("${bad}")
change("${keys}" "${guard}" "${guard}\n${sig}")
accept_config()
run_dem(OFF)
reject_change("${keys}" "${sig}" "#define AOSAR_DEM_SIGNIFICANCE STD_OFF"
    "Invalid Dem significance switch")
reject_change("${dtc}" "AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE"
    "AOSAR_DEM_SIGNIFICANCE_UNSPECIFIED" "${bad}")
reject_change("${dtc}" "AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT"
    "(Aosar_DemSignificanceType)3" "${bad}")
reject_change("${dtc}" "2u, 0x90u, 4u" "2u, 0x90u, 248u" "${bad}")
if(cross)
    reject_target("${keys}" "${sig}" "" "Inconsistent AOSAR_DEM_SIGNIFICANCE")
    reject_target("${keys}" "Aosar_DemSignificanceType Significance;"
        "uint8 Significance;" "Invalid Dem significance encoding")
endif()
write_input("${keys}" "${old_keys}")
write_input("${dtc}" "${old_table}")
accept_config()
reject_change("${dtc}" "${user}" "{ 3u, 0xffu, 4u }" "${bad}")
reject_change("${dtc}" "{ 3u, 0x02u, 3u }," "${last}" "${bad}")
reject_change("${dtc}" "1u, 0xffu" "0u, 0xffu" "${bad}")
reject_change("${dtc}" "8u, 0x0fu" "0u, 0x0fu" "${bad}")
reject_change("${dtc}" "0u, 255u" "0u, 0u" "${bad}")
reject_change("${dtc}" "AOSAR_DEM_DISPLACEMENT_FULL"
    "(Aosar_DemDisplacementType)3" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "AOSAR_DEM_DISPLACEMENT_FULL,"
        "AOSAR_DEM_DISPLACEMENT_FULL = 3,"
        "Invalid Dem displacement encoding")
    reject_target("${keys}" "Aosar_DemDisplacementType Displacement;"
        "uint8 Displacement;" "Invalid Dem DTC types")
    reject_target("${keys}" "uint8 Capacity;" "uint16 Capacity;"
        "Invalid Dem DTC types")
endif()
# Repeat the combined displacement with the generated bit 5 policy.
file(READ "${keys}" plain)
file(READ "${policy}" cycles)
change("${policy}" "#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT"
    "#ifndef AOSAR_NATIVE_DEM_NVM")
change("${keys}" "#ifdef AOSAR_DEM_NVM_AGING_COUNT"
    "#ifndef AOSAR_NATIVE_DEM_NVM")
run_dem(OFF)
write_input("${keys}" "${plain}")
write_input("${policy}" "${cycles}")
change("${dtc}" "ON_TEST_FAILED" "ON_CONFIRMED")
run_dem(OFF)
change("${dtc}" "DISPLACEMENT_FULL,\n      AOSAR_DEM_TRIGGER_ON_CONFIRMED"
    "DISPLACEMENT_FULL,\n      AOSAR_DEM_TRIGGER_ON_TEST_FAILED")
change("${dtc}" "DISPLACEMENT_FULL" "DISPLACEMENT_NONE")
run_dem(OFF)

change("${dtc}" "1u, 0xffu" "2u, 0xffu")
change("${dtc}" "0xffu, AOSAR_DEM_DISPLACEMENT_NONE"
    "0xffu, AOSAR_DEM_DISPLACEMENT_FULL")
change("${policy}" "${cycle_guard}" "${visible_switch}")
file(READ "${dtc}" pair)
foreach(bus IN ITEMS classic fd)
    if(bus STREQUAL "fd")
        change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
            ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
        availability(ON)
    endif()
    write_input("${dtc}" "${pair}")
    run_dem(OFF)
    change("${dtc}" "DISPLACEMENT_FULL" "DISPLACEMENT_PRIO_OCC")
    run_dem(OFF)
endforeach()
file(READ "${dtc}" chronological)
write_input("${dtc}" "${pair}")
change("${keys}" "ATTRIBUTE_COUNT 3u" "ATTRIBUTE_COUNT 4u")
change("${dtc}" "{ 0u, 1u } };" "{ 0u, 1u }, { 0u, 128u } };")
change("${dtc}" "0x123456u, 0u" "0x123456u, 3u")
run_dem(OFF)
write_input("${dtc}" "${chronological}")
write_input("${keys}" "${plain}")
enable_fdc()
accept_config()
run_dem(OFF)

# Insert 253 mapped codes between the existing combined code and
# 0xfffffe. Keep event keys and DTC indices independent at the boundary.
change("${keys}" "#define ${elements} 266u" "")
change("${ecu}/include/events.h" "EVENT_COUNT           7u"
    "EVENT_COUNT           260u")
change("${keys}" "DTC_COUNT 5u" "DTC_COUNT 258u")
change("${dtc}" "2u, 0xffu" "255u, 0xffu")
change("${dtc}" "13u, 3u, 2u" "13u, 3u, 255u")
set(extra_events "")
set(extra_cycles "")
set(extra_codes "")
set(extra_links "")
foreach(id RANGE 22 274)
    math(EXPR index "${id} - 17")
    math(EXPR code "0x123457 + ${id} - 22")
    math(EXPR key "${id} - 20")
    string(APPEND extra_events
        "{ ${id}u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING, "
        "AOSAR_DEM_COUNTER_BASED },\n")
    string(APPEND extra_cycles "{ ${id}u, 0u, 1u, FALSE, TRUE },\n")
    string(APPEND extra_codes "{ ${code}u, 0u },\n")
    string(APPEND extra_links "{ ${id}u, ${index}u, ${key}u },\n")
endforeach()
change("${c}" "{ 65534u," "${extra_events}{ 65534u,")
change("${cycle}" "{ 65534u," "${extra_cycles}{ 65534u,")
change("${dtc}" "{ 0xfffffeu," "${extra_codes}{ 0xfffffeu,")
change("${dtc}" "{ 65535u, 6u, 3u }"
    "${extra_links}{ 65535u, 259u, 256u }")
accept_config()
run_dem(OFF)

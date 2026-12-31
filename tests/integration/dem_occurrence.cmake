# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
list(APPEND configure -DTEST_OCCURRENCE=ON)
set_priorities()
change("${dtc}" "16u, 0xffu" "2u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
change("${dtc}" "ON_TEST_FAILED }" "ON_TEST_FAILED, AOSAR_DEM_PROCESS_OCCCTR_TF }")
change("${dtc}" "ON_CONFIRMED }" "ON_CONFIRMED, AOSAR_DEM_PROCESS_OCCCTR_CDTC }")
string(CONCAT options "#define AOSAR_DEMDTC_CFG_H\n"
    "#define AOSAR_DEM_OCCURRENCE STD_ON\n"
    "#define AOSAR_DEM_EXTENDED_ELEMENT_COUNT 4u")
change("${keys}" "#define AOSAR_DEMDTC_CFG_H" "${options}")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 112u")
string(CONCAT entries "#define AOSAR_DEM_NVM_RECORD 84u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 10u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 3u")
change("${block}" "${shutdown}" "${entries}")
run_dem(OFF)
configure_cross()
accept_config()
set(bad "Invalid native Dem configuration")
reject_change("${dtc}" "AOSAR_DEM_PROCESS_OCCCTR_TF"
    "(Aosar_DemOccurrenceType)2" "${bad}")
reject_change("${dtc}" "3u, 1u, 5u" "3u, 1u, 6u" "${bad}")
reject_change("${dtc}" ", 1u, 5u }" ", 1u, 4u }" "${bad}")
# One occurrence selector in the user memory suffices for the ECU.
file(READ "${dtc}" original)
change("${dtc}" ", 1u, 5u }" ", 1u, 4u }")
change("${dtc}" "3u, 1u, 4u" "3u, 1u, 5u")
accept_config()
write_input("${dtc}" "${original}")
reject_change("${block}" "VERSION 10u" "VERSION 9u" "Invalid Dem")
reject_change("${block}" "RECORD 84u" "RECORD 83u" "Invalid Dem status storage")
reject_change("${block}" "${entries}" "${shutdown}"
    "Stored Dem occurrences require ordered entries")
reject_change("${keys}" "OCCURRENCE STD_ON" "OCCURRENCE STD_OFF"
    "Invalid Dem occurrence encoding")
accept_config()
if(cross)
    reject_target("${keys}" "Aosar_DemOccurrenceType Occurrence;"
        "uint8 Occurrence;" "Invalid Dem occurrence type")
endif()

# All three operation cycle counters share the slot with OCCCTR.
set(counts "#define AOSAR_DEM_CYCLE_COUNTERS STD_ON")
reject_change("${keys}" "${options}" "${options}\n${counts}" "${bad}")
function(cycle_counts det)
    file(READ "${dtc}" rows)
    file(READ "${keys}" saved)
    change("${keys}" "EXTENDED_ELEMENT_COUNT 4u" "EXTENDED_ELEMENT_COUNT 16u")
    foreach(i RANGE 0 3)
        string(CONCAT more "{ ${i}u, 1u, 5u }, { ${i}u, 2u, 251u }, "
            "{ ${i}u, 2u, 252u }, { ${i}u, 2u, 253u }")
        change("${dtc}" "{ ${i}u, 1u, 5u }" "${more}")
    endforeach()
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    if(det)
        reject_config("${bad}")
    endif()
    change("${keys}" "${guard}" "${guard}\n${counts}")
    run_dem(${det})
    if(det)
        reject_change("${keys}" "CYCLE_COUNTERS STD_ON"
            "CYCLE_COUNTERS STD_OFF" "Invalid Dem cycle counter switch")
        reject_change("${cycle}" "2u, 0u, 1u" "2u, 1u, 1u" "${bad}")
        reject_change("${dtc}" "2u, 251u" "2u, 250u" "${bad}")
        accept_config()
        if(cross)
            reject_target("${keys}" "${counts}" ""
                "Inconsistent AOSAR_DEM_CYCLE_COUNTERS")
        endif()
    endif()
    set(tested "#define AOSAR_DEM_TESTED_CYCLES STD_ON")
    if(det)
        reject_change("${keys}" "${counts}" "${counts}\n${tested}" "${bad}")
    endif()
    change("${keys}" "${counts}" "${counts}\n${tested}")
    change("${keys}" "EXTENDED_ELEMENT_COUNT 16u" "EXTENDED_ELEMENT_COUNT 28u")
    # Exclude TFTOC and TNCTOC from the public mask.
    change("${dtc}" "2u, 0xffu" "2u, 0xbdu")
    foreach(i RANGE 0 3)
        set(last "{ ${i}u, 2u, 253u }")
        string(CONCAT more "${last}, { ${i}u, 3u, 250u }, "
            "{ ${i}u, 3u, 249u }, { ${i}u, 3u, 250u }")
        change("${dtc}" "${last}" "${more}")
    endforeach()
    run_dem(${det})
    if(det)
        reject_change("${keys}" "${counts}" ""
            "Dem tested cycles require cycle counters")
        reject_change("${keys}" "TESTED_CYCLES STD_ON"
            "TESTED_CYCLES STD_OFF" "Invalid Dem tested cycle switch")
        reject_change("${dtc}" "3u, 249u" "3u, 248u" "${bad}")
        accept_config()
        if(cross)
            reject_target("${keys}" "${tested}" ""
                "Inconsistent AOSAR_DEM_TESTED_CYCLES")
        endif()
        file(READ "${block}" volatile)
        set(base "#define AOSAR_DEM_NVM_CYCLE_BASE 10u")
        set(stride "#define AOSAR_DEM_NVM_CYCLE_STRIDE 5u")
        change("${block}" "STATE_VERSION 10u"
            "STATE_VERSION 26u\n${base}\n${stride}")
        change("${block}" "RECORD 84u" "RECORD 99u")
        change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
            "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
        change("${keys}" "DTC_IMMEDIATE_COUNT 2u" "DTC_IMMEDIATE_COUNT 3u")
        change("${dtc}" "{ 1u, 3u }" "{ 1u, 2u, 3u }")
        run_dem(ON)
        reject_change("${block}" "${stride}" ""
            "Incomplete Dem nonvolatile cycle counters")
        reject_change("${block}" "${base}" ""
            "Incomplete Dem nonvolatile cycle counters")
        reject_change("${block}" "CYCLE_STRIDE 5u" "CYCLE_STRIDE 3u"
            "Invalid Dem tested counter stride")
        reject_change("${block}" "CYCLE_BASE 10u" "CYCLE_BASE 26u"
            "Invalid Dem cycle counter layout")
        reject_change("${block}" "VERSION 26u" "VERSION 25u"
            "Invalid Dem cycle counter layout")
        reject_change("${block}" "RECORD 99u" "RECORD 98u"
            "Invalid Dem status storage")
        accept_config()
        if(cross)
            reject_target("${block}" "${base}" ""
                "Inconsistent AOSAR_DEM_NVM_CYCLE_BASE")
        endif()
        write_input("${block}" "${volatile}")
    endif()
    write_input("${dtc}" "${rows}")
    write_input("${keys}" "${saved}")
endfunction()
cycle_counts(ON)

# Disabling combination requires a distinct destination for event 2.
reject_change("${keys}" "COMBINE_ON_STORAGE STD_ON"
    "COMBINE_ON_STORAGE STD_OFF" "${bad}")
file(READ "${dtc}" combined)
file(READ "${keys}" header)
change("${dtc}" "{ 2u, 1u, 1u }" "{ 2u, 1u, 4u }")
change("${dtc}" "{ 3u, 1u, 5u }" "{ 3u, 1u, 5u }, { 4u, 1u, 5u }")
change("${keys}" "EXTENDED_ELEMENT_COUNT 4u" "EXTENDED_ELEMENT_COUNT 5u")
change("${keys}" "COMBINE_ON_STORAGE STD_ON" "COMBINE_ON_STORAGE STD_OFF")
change("${cycle}" "65535u, 2u, 1u" "65535u, 0u, 2u")
change("${dtc}" "ON_CONFIRMED," "ON_TEST_FAILED,")
file(READ "${dtc}" user_cdtc)
accept_config()
run_dem(OFF)
change("${dtc}" "PROCESS_OCCCTR_CDTC" "PROCESS_OCCCTR_TF")
run_dem(OFF)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
run_dem(ON)
write_input("${dtc}" "${user_cdtc}")
run_dem(ON)
change("${cycle}" "65535u, 0u, 2u" "65535u, 2u, 1u")
write_input("${keys}" "${header}")
write_input("${dtc}" "${combined}")

# Only the primary policy changes. Exercise threshold timing on CAN FD.
change("${dtc}" "PROCESS_OCCCTR_TF" "PROCESS_OCCCTR_CDTC")
set(adaptable AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT)
change("${keys}" "${options}" "${options}\n#define ${adaptable} 1u")
run_dem(ON)
reject_change("${keys}" "#define ${adaptable} 1u" "" "${bad}")
reject_change("${keys}" "#define ${adaptable} 1u" "#define ${adaptable} 2u" "${bad}")
accept_config()

# Volatile debouncing allows the combined members to report before Init.
file(READ "${block}" stored)
file(READ "${c}" counters)
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "RECORD 84u" "RECORD 72u")
change("${c}" "-1, TRUE }" "-1, FALSE }")
change("${c}" "TRUE }\n    };" "FALSE }\n    };")
run_dem(OFF)
write_input("${block}" "${stored}")
write_input("${c}" "${counters}")
change("${keys}" "#define ${adaptable} 1u" "")

change("${dtc}" "TEST_FAILED, AOSAR_DEM_PROCESS_OCCCTR_CDTC"
    "TEST_FAILED, AOSAR_DEM_PROCESS_OCCCTR_TF")
change("${block}" "RECORD 84u"
    "RECORD 109u\n#define AOSAR_DEM_NVM_AGING_COUNT 3u")
change("${block}" "RECORD 109u"
    "RECORD 109u\n#define AOSAR_DEM_NVM_INDICATOR_COUNT 6u")
change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
    "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
change("${keys}" "DTC_IMMEDIATE_COUNT 2u" "DTC_IMMEDIATE_COUNT 3u")
change("${dtc}" "{ 1u, 3u }" "{ 1u, 2u, 3u }")
run_dem(OFF)
enable_fdc()
run_dem(ON)
accept_config()

# No state block or persistent counters.
file(REMOVE "${block}" "${slots}")
run_dem(OFF)
cycle_counts(OFF)

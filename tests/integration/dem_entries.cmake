# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
list(APPEND configure -DTEST_ORDERED_ENTRIES=ON)
set_priorities()
change("${dtc}" "16u, 0xffu" "2u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 112u")
string(CONCAT entries "#define AOSAR_DEM_NVM_RECORD 81u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 9u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 3u")
change("${block}" "${shutdown}" "${entries}")
file(READ "${block}" basic)
set(elements AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
change("${keys}" "#define AOSAR_DEMDTC_CFG_H"
    "#define AOSAR_DEMDTC_CFG_H\n#define ${elements} 9u")
run_dem(OFF)
configure_cross()
accept_config()
check_uds_changes(general)
check_clear_allowed(ON)

ordered_availability(OFF)

# Repeat the live element next to the unadjusted count. Hide both UDS
# bits from diagnostic reads without changing their internal values.
function(first_active det)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    set(flag "#define AOSAR_DEM_AGING_FIRST_ACTIVE STD_ON")
    set(total "#define ${elements} 9u")
    set(error "Invalid native Dem configuration")
    if(NOT det)
        reject_change("${keys}" "${total}" "${total}\n${flag}" "${error}")
    endif()
    change("${dtc}" "2u, 0xffu" "2u, 0xbdu")
    change("${dtc}" "1u, 0x02u, 3u" "1u, 0x02u, 247u")
    change("${dtc}" "1u, 0x02u, 4u" "1u, 0x02u, 247u")
    change("${dtc}" "3u, 0x02u, 3u" "3u, 0x02u, 247u")
    change("${dtc}" "{ 1u, 0u, 2u }" "{ 1u, 0u, 3u }")
    if(NOT det)
        reject_config("${error}")
    endif()
    change("${keys}" "${total}" "${total}\n${flag}")
    run_dem(${det})
    accept_config()
    if(NOT det)
        reject_change("${keys}" "${flag}" "#define AOSAR_DEM_AGING_FIRST_ACTIVE STD_OFF"
            "Invalid Dem first active aging switch")
        if(cross)
            reject_target("${keys}" "${flag}" "" "Inconsistent AOSAR_DEM_AGING_FIRST_ACTIVE")
        endif()
    endif()
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
    accept_config()
endfunction()
first_active(OFF)

set(bad "Invalid native Dem configuration")
foreach(invalid IN ITEMS "2u, 0u, 4u" "2u, 0xf0u, 4u" "2u, 0xefu, 5u"
        "2u, 0xefu, 0u" "1u, 0x01u, 4u" "2u, 0x01u, 4u")
    reject_change("${dtc}" "2u, 0xefu, 4u" "${invalid}" "${bad}")
endforeach()
foreach(index IN ITEMS 4 5)
    reject_change("${dtc}" "3u, 0x02u" "${index}u, 0x02u" "${bad}")
endforeach()
# Reverse the layout of record 1 without relying on line wrapping.
file(READ "${dtc}" saved)
change("${dtc}" "1u, 0x02u, 3u" "1u, 0x01u, 2u")
change("${dtc}" "1u, 0x02u, 4u" "1u, 0x01u, 1u")
reject_config("${bad}")
write_input("${dtc}" "${saved}")
reject_change("${dtc}" "2u, 0xffu" "1u, 0xffu" "${bad}")
reject_change("${dtc}" "1u, 0x0fu" "2u, 0x0fu" "${bad}")
reject_change("${dtc}" "DtcLayoutId = 0x12345678u"
    "DtcLayoutId = 0x12345679u" "${bad}")
reject_change("${block}" "NVM_RECORD 81u" "NVM_RECORD 80u"
    "Invalid Dem status storage")
reject_change("${block}" "NVM_ENTRY_COUNT 3u" "NVM_ENTRY_COUNT 0u"
    "Invalid Dem entry storage")
reject_change("${block}" "VERSION 9u" "VERSION 2u" "Invalid Dem")
reject_change("${block}" "VERSION 9u" "VERSION 10u" "Invalid Dem")
reject_change("${block}" "${entries}" "${shutdown}" "${bad}")
reject_change("${block}" "${entries}"
    "${entries}\n#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u"
    "Ordered Dem entries require a version without separate flags")
accept_config()
if(cross)
    reject_target("${keys}" "uint8 Element;" "uint16 Element;"
        "Invalid Dem extended element types")
    reject_target("${keys}" "#define ${elements} 9u"
        "#define ${elements} 10u" "Inconsistent ${elements}" repeat)
    reject_target("${keys}" "extern const uint32 Aosar_DemDtcLayoutId;"
        "extern const uint16 Aosar_DemDtcLayoutId;"
        "Invalid Dem entry layout ID")
    set(key AOSAR_DEM_NVM_ENTRY_COUNT)
    reject_target("${block}" "#define ${key} 3u"
        "enum { ${key} = 3u };" "Inconsistent ${key}" repeat)
    reject_target("${block}" "#define ${key} 3u"
        "#define ${key} 2u" "Inconsistent ${key}" repeat)
endif()

# Ordered entries carry first occurrence in the resident key itself.
# The DTC policy changes, but the v9 record needs no extra flag bytes.
function(run_first)
    file(READ "${keys}" header)
    file(READ "${dtc}" source)
    set(count AOSAR_DEM_DTC_IMMEDIATE_COUNT)
    set(policy "#define ${count} 3u")
    change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
        "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
    if(ARGC)
        # Code 2 (event 13) remains deferred on the first run.
        run_dem(OFF)
    endif()
    change("${keys}" "#define ${count} 2u" "${policy}")
    set(rows "{ 1u, 2u, 3u }")
    change("${dtc}" "{ 1u, 3u }" "${rows}")
    run_dem(OFF)
    if(ARGV0 STREQUAL "checks")
        ordered_availability(ON)
        check_clear_allowed(ON)
        accept_config()
        foreach(invalid IN ITEMS "1u, 1u, 3u" "2u, 1u, 3u" "1u, 2u, 4u"
                "1u, 2u, 5u")
            reject_change("${dtc}" "${rows}" "{ ${invalid} }" "${bad}")
        endforeach()
        accept_config()
        if(cross)
            set(type "extern const uint16 Aosar_DemImmediateDtcs[${count}];")
            reject_target("${keys}" "${type}"
                "extern const uint32 Aosar_DemImmediateDtcs[${count}];"
                "Invalid Dem first occurrence index")
            reject_target("${keys}" "${policy}" "#define ${count} 4u"
                "Inconsistent ${count}" repeat)
        endif()
        run_dem(ON)
    endif()
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${source}")
endfunction()
run_first(checks)
accept_config()

# Vary the trigger, bit 5 handling and optional sections independently.
file(READ "${dtc}" full)
change("${dtc}" "DISPLACEMENT_FULL" "DISPLACEMENT_NONE")
run_dem(OFF)
run_first()
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
run_dem(OFF)
write_input("${dtc}" "${full}")
run_dem(OFF)
change("${dtc}" "DISPLACEMENT_FULL" "DISPLACEMENT_PRIO_OCC")
run_dem(OFF)
string(CONCAT aging "#define AOSAR_DEM_NVM_RECORD 94u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 9u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 3u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u")
change("${block}" "${entries}" "${aging}")
first_active(ON)
run_dem(OFF)

# An unconfirmed failure can follow an aged, still pending sibling.
function(check_retired_availability)
    file(READ "${keys}" header)
    file(READ "${cycle}" cycles)
    file(READ "${dtc}" table)
    change("${keys}" "AGING_TESTED TRUE" "AGING_TESTED FALSE")
    change("${keys}" "AGING_NOT_FAILED TRUE" "AGING_NOT_FAILED FALSE")
    change("${cycle}" "2u, 0u, 1u, FALSE, FALSE" "2u, 0u, 1u, FALSE, TRUE")
    change("${dtc}" "ON_TEST_FAILED" "ON_CONFIRMED")
    ordered_availability(ON)
    write_input("${dtc}" "${table}")
    write_input("${cycle}" "${cycles}")
    write_input("${keys}" "${header}")
endfunction()
check_retired_availability()

change("${block}" "NVM_RECORD 94u"
    "NVM_RECORD 106u\n#define AOSAR_DEM_NVM_INDICATOR_COUNT 6u")
run_dem(OFF)
ordered_availability(ON)
run_first()
write_input("${dtc}" "${full}")

# A single slot forces two successive evictions. The middle code either
# waits for shutdown or fails to write. Both leave the group on disk.
function(run_chain)
    file(READ "${keys}" header)
    file(READ "${block}" layout)
    change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
        "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
    change("${block}" "NVM_RECORD 106u" "NVM_RECORD 104u")
    change("${block}" "NVM_ENTRY_COUNT 3u" "NVM_ENTRY_COUNT 2u")
    change("${dtc}" "2u, 0xffu" "1u, 0xffu")
    change("${keys}" "ATTRIBUTE_COUNT 3u" "ATTRIBUTE_COUNT 4u")
    change("${dtc}" "{ 0u, 1u } };" "{ 0u, 1u }, { 0u, 2u } };")
    change("${dtc}" "0x100u, 0u" "0x100u, 3u")
    change("${dtc}" "{ 1u, 3u }" "{ 1u, 2u }")
    run_dem(OFF)
    change("${dtc}" "{ 1u, 2u }" "{ 0u, 2u }")
    run_dem(ON)
    write_input("${keys}" "${header}")
    write_input("${block}" "${layout}")
    write_input("${dtc}" "${full}")
endfunction()
run_chain()

change("${keys}" "AGING_CLEAR_TFSLC TRUE" "AGING_CLEAR_TFSLC FALSE")
ordered_availability(ON)
run_dem(OFF)
enable_fdc()
accept_config()
run_dem(OFF)

run_first(deferred)

# Leave 253 unused DTCs below the last primary code. The two highest
# mapped keys are now 256 and 257, while the memory capacities stay put.
change("${keys}" "#define ${elements} 9u" "")
change("${keys}" "AOSAR_DEM_DTC_COUNT 5u" "AOSAR_DEM_DTC_COUNT 258u")
set(unused "")
foreach(code RANGE 1200000 1200252)
    string(APPEND unused "{ ${code}u, 0u },\n")
endforeach()
change("${dtc}" "{ 0xfffffeu," "${unused}{ 0xfffffeu,")
change("${dtc}" "13u, 3u, 2u" "13u, 3u, 255u")
change("${dtc}" "65535u, 6u, 3u" "65535u, 6u, 256u")
change("${dtc}" "3u, 2u, 1u" "256u, 2u, 1u")
accept_config()
run_dem(OFF)

# Volatile counters allow both members to report before Init. Keep
# FDC without aging, lamps or persistent counters (twelve fewer bytes).
change("${c}" "-1, TRUE, 2" "-1, FALSE, 2")
change("${c}" "TRUE, 0 }\n    };" "FALSE, 0 }\n    };")
change("${dtc}" "ON_CONFIRMED" "ON_FDC_THRESHOLD")
write_input("${block}" "${basic}")
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "NVM_RECORD 81u" "NVM_RECORD 69u")
accept_config()
run_dem(OFF)
run_dem(ON)

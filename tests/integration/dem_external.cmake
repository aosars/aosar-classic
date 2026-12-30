# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
list(APPEND configure -DTEST_EXTERNAL=ON)
set_priorities()
enable_fdc()
change("${dtc}" "ON_FDC_THRESHOLD" "ON_TEST_FAILED")
change("${dtc}" "ON_CONFIRMED" "ON_TEST_FAILED")
change("${dtc}" "16u, 0xffu" "1u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
configure_file("${fixture}/Dem_Externals.h"
    "${ecu}/include/Dem_Externals.h" COPYONLY)
string(CONCAT options "#define AOSAR_DEMDTC_CFG_H\n"
    "#define AOSAR_DEM_EXTENDED_ELEMENT_COUNT 17u\n"
    "#define AOSAR_DEM_EXTERNAL_READER_COUNT 2u\n"
    "#define AOSAR_DEM_EXTERNAL_RECORD_COUNT 13u\n"
    "#define AOSAR_DEM_EXTERNAL_BYTES 15u")
change("${keys}" "#define AOSAR_DEMDTC_CFG_H" "${options}")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 112u")
string(CONCAT entries "#define AOSAR_DEM_NVM_RECORD 92u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 9u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u\n"
    "#define AOSAR_DEM_NVM_ENTRY_COUNT 2u")
change("${block}" "${shutdown}" "${entries}")
run_dem(OFF)
configure_cross()
accept_config()
set(bad "Invalid native Dem configuration")
foreach(row IN ITEMS "4u, 3u, 1u" "3u, 2u, 1u" "3u, 3u, 2u"
        "3u, 3u, 32u" "3u, 3u, 5u" "3u, 3u, 0u")
    reject_change("${dtc}" "3u, 3u, 1u" "${row}" "${bad}")
endforeach()
reject_change("${dtc}" "0u, 0u, 16u, FALSE" "0u, 0u, 16u, TRUE" "${bad}")
reject_change("${dtc}" "1u, 3u, 7u" "1u, 3u, 8u" "${bad}")
reject_change("${dtc}" "1u, 3u, 7u" "1u, 3u, 5u" "${bad}")
reject_change("${dtc}" "READER_COUNT] = { 1u" "READER_COUNT] = { 0u" "${bad}")
reject_change("${dtc}" "ON_TEST_FAILED" "ON_CONFIRMED" "${bad}")
reject_change("${keys}" "EXTERNAL_BYTES 15u" "EXTERNAL_BYTES 16u" "${bad}")
reject_change("${keys}" "#define AOSAR_DEM_EXTERNAL_BYTES 15u" ""
    "Incomplete Dem external record configuration")
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 0" "${bad}")
reject_change("${cycle}" "2u, 0u, 1u" "2u, 1u, 1u" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "#define AOSAR_DEM_EXTERNAL_BYTES 15u"
        "#define AOSAR_DEM_EXTERNAL_BYTES 16u"
        "Inconsistent AOSAR_DEM_EXTERNAL_BYTES")
    reject_target("${keys}" "uint16 First;" "uint32 First;"
        "Invalid Dem external record types")
endif()

# Reuse the stored threshold frames from dem_freeze on both buses.
function(shared_threshold base version total det)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    file(READ "${block}" original)
    string(CONCAT frames "${options}\n"
        "#define AOSAR_DEM_FREEZE_ELEMENT_COUNT 5u\n"
        "#define AOSAR_DEM_FREEZE_BYTES 50u\n"
        "#define AOSAR_DEM_FREEZE_RECORD_COUNT 14u\n"
        "#define TEST_FRAME_POLICIES 1u\n"
        "#define TEST_FRAME_THRESHOLD 1u")
    change("${keys}" "${options}" "${frames}")
    change("${dtc}" "ON_TEST_FAILED"
        "ON_TEST_FAILED, AOSAR_DEM_FF_RECNUM_CONFIGURED")
    change("${block}" "NVM_BYTES 112u" "NVM_BYTES 176u")
    math(EXPR length "${total} - 74")
    change("${block}" "STATE_VERSION ${base}u" "STATE_VERSION ${version}u")
    change("${block}" "NVM_RECORD ${length}u"
        "NVM_RECORD ${total}u\n#define AOSAR_DEM_NVM_FREEZE_BYTES 74u")
    run_dem(${det})
    accept_config()
    write_input("${block}" "${original}")
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
endfunction()
shared_threshold(9 17 166 OFF)

change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
change("${block}" "STATE_VERSION 9u" "STATE_VERSION 10u")
change("${block}" "NVM_RECORD 92u" "NVM_RECORD 94u")
change("${keys}" "${options}"
    "${options}\n#define AOSAR_DEM_OCCURRENCE STD_ON")
change("${dtc}" "ON_TEST_FAILED }"
    "ON_TEST_FAILED, AOSAR_DEM_PROCESS_OCCCTR_TF }")
run_dem(ON)
accept_config()

shared_threshold(10 18 168 ON)

# Volatile debounce counters allow reports in the early window.
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "NVM_RECORD 94u" "NVM_RECORD 82u")
change("${c}" "-1, TRUE, 2" "-1, FALSE, 2")
change("${c}" "TRUE, 0 }\n    };" "FALSE, 0 }\n    };")
run_dem(ON)
accept_config()

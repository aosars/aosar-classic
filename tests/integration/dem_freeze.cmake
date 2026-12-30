# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
list(APPEND configure -DTEST_FREEZE=ON)
set_priorities()
configure_file("${fixture}/Dem_Externals.h"
    "${ecu}/include/Dem_Externals.h" COPYONLY)
string(CONCAT options "#define AOSAR_DEMDTC_CFG_H\n"
    "#define AOSAR_DEM_FREEZE_ELEMENT_COUNT 5u\n"
    "#define AOSAR_DEM_FREEZE_BYTES 6u")
change("${keys}" "#define AOSAR_DEMDTC_CFG_H" "${options}")
change("${dtc}" "16u, 0xffu" "1u, 0xffu")
change("${dtc}" "8u, 0x0fu" "1u, 0x0fu")
change("${dtc}" "ON_CONFIRMED }" "ON_TEST_FAILED }")
change("${dtc}" "ON_TEST_FAILED }"
    "ON_TEST_FAILED, AOSAR_DEM_FF_RECNUM_CALCULATED }")

# v9 stores both slots and aging but no snapshot bytes.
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
reject_change("${keys}" "FREEZE_BYTES 6u" "FREEZE_BYTES 7u" "${bad}")
reject_change("${dtc}" "RECNUM_CALCULATED" "RECNUM_CONFIGURED" "${bad}")
reject_change("${dtc}" "ON_TEST_FAILED," "ON_CONFIRMED," "${bad}")
foreach(row IN ITEMS "4u, 0xf1a1u, 5u, 1u" "5u, 0xf1a1u, 5u, 1u"
        "0u, 0xf1a1u, 5u, 1u" "3u, 0xf1a1u, 4u, 1u"
        "3u, 0xf1a1u, 5u, 0u")
    reject_change("${dtc}" "3u, 0xf1a1u, 5u, 1u" "${row}" "${bad}")
endforeach()
# A DID cannot start again after a different DID in the same frame.
reject_change("${dtc}" "0xf1a1u, 1u, 1u" "0x123u, 1u, 1u" "${bad}")
accept_config()
if(cross)
    reject_target("${keys}" "AOSAR_DEM_FF_RECNUM_CALCULATED,"
        "AOSAR_DEM_FF_RECNUM_CALCULATED = 2,"
        "Invalid Dem freeze frame numbering")
    reject_target("${keys}" "uint16 DataId;" "uint32 DataId;"
        "Invalid Dem freeze frame types")
    reject_target("${keys}" "#define AOSAR_DEM_FREEZE_BYTES 6u"
        "#define AOSAR_DEM_FREEZE_BYTES 7u"
        "Inconsistent AOSAR_DEM_FREEZE_BYTES")
endif()

# Reserve 2 one-byte records, 3 four-byte records and 255 one-byte records.
function(multiple_records version record det)
    file(READ "${keys}" original_keys)
    change("${keys}" "FREEZE_BYTES 6u"
        "FREEZE_BYTES 269u\n#define AOSAR_DEM_FREEZE_MULTIPLE STD_ON")
    if(version GREATER 0)
        file(READ "${block}" original_block)
        math(EXPR previous "${version} - 2")
        math(EXPR length "${record} - 263")
        change("${block}" "NVM_BYTES 112u" "NVM_BYTES 384u")
        change("${block}" "NVM_FREEZE_BYTES 11u" "NVM_FREEZE_BYTES 274u")
        change("${block}" "NVM_RECORD ${length}u" "NVM_RECORD ${record}u")
        change("${block}" "STATE_VERSION ${previous}u"
            "STATE_VERSION ${version}u")
    endif()
    run_dem(${det})
    accept_config()
    if(version EQUAL 13)
        reject_change("${dtc}" "0u, 255u," "1u, 255u," "${bad}")
        reject_change("${dtc}" "{ 2u, 3u," "{ 2u, 0u," "${bad}")
        reject_change("${dtc}" "0xf1a1u, 14u" "0xf1a1u, 13u" "${bad}")
        reject_change("${dtc}" "RECNUM_CALCULATED" "RECNUM_CONFIGURED"
            "${bad}")
        reject_change("${block}" "STATE_VERSION 13u" "STATE_VERSION 11u"
            "Invalid Dem multi-record version")
        if(cross)
            reject_target("${keys}" "typedef uint8 Test_DemLimitType;"
                "typedef uint16 Test_DemLimitType;"
                "Invalid Dem freeze frame limit type")
        endif()
    endif()
    if(version GREATER 0)
        write_input("${block}" "${original_block}")
    endif()
    write_input("${keys}" "${original_keys}")
endfunction()

# The same limits can be RAM-only on an unchanged v9 block.
multiple_records(0 0 OFF)

# Two immediate primary keys compete. The user key waits for shutdown.
file(READ "${keys}" ram_keys)
file(READ "${dtc}" ram_table)
file(READ "${block}" ram_block)
change("${keys}" "#ifdef AOSAR_DEM_NVM_IMMEDIATE_COUNT"
    "#ifdef AOSAR_DEM_NVM_ENTRY_COUNT")
change("${dtc}" "{ 1u, 3u };" "{ 1u, 2u };")
change("${block}" "NVM_RECORD 92u"
    "NVM_RECORD 103u\n#define AOSAR_DEM_NVM_FREEZE_BYTES 11u")
change("${block}" "STATE_VERSION 9u" "STATE_VERSION 11u")
run_dem(OFF)
accept_config()
multiple_records(13 366 OFF)
reject_change("${block}" "STATE_VERSION 11u" "STATE_VERSION 13u"
    "Invalid Dem single-record version")
reject_change("${block}" "NVM_FREEZE_BYTES 11u" "NVM_FREEZE_BYTES 10u"
    "Invalid Dem freeze frame storage")
reject_change("${block}" "NVM_RECORD 103u" "NVM_RECORD 102u"
    "Invalid Dem status storage")
reject_change("${block}" "STATE_VERSION 11u" "STATE_VERSION 9u"
    "Invalid Dem")
reject_change("${block}" "STATE_VERSION 11u" "STATE_VERSION 12u"
    "Invalid Dem cycle storage")
if(cross)
    reject_target("${block}" "#define AOSAR_DEM_NVM_FREEZE_BYTES 11u"
        "#define AOSAR_DEM_NVM_FREEZE_BYTES 12u"
        "Inconsistent AOSAR_DEM_NVM_FREEZE_BYTES")
endif()
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
change("${block}" "STATE_VERSION 11u" "STATE_VERSION 12u")
change("${block}" "NVM_RECORD 103u" "NVM_RECORD 105u")
string(CONCAT counted "${options}\n"
    "#define AOSAR_DEM_OCCURRENCE STD_ON\n"
    "#define AOSAR_DEM_EXTENDED_ELEMENT_COUNT 4u")
change("${keys}" "${options}" "${counted}")
change("${dtc}" "RECNUM_CALCULATED }"
    "RECNUM_CALCULATED, AOSAR_DEM_PROCESS_OCCCTR_TF }")
run_dem(ON)
accept_config()
multiple_records(14 368 ON)
write_input("${keys}" "${ram_keys}")
write_input("${dtc}" "${ram_table}")
write_input("${block}" "${ram_block}")
run_dem(ON)

# Older images restore TF without ordered slots. Leave room for all
# mapped codes and distinguish a repeated early report from a new edge.
change("${dtc}" "1u, 0xffu" "3u, 0xffu")
change("${block}" "${entries}" "${shutdown}")
run_dem(OFF)
change("${block}" "${shutdown}" "${first}")
run_dem(ON)
string(CONCAT aging "#define AOSAR_DEM_NVM_RECORD 86u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 4u\n"
    "#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u")
change("${block}" "${first}" "${aging}")
run_dem(OFF)
change("${block}" "NVM_STATE_VERSION 4u" "NVM_STATE_VERSION 5u")
change("${block}" "NVM_RECORD 86u"
    "NVM_RECORD 98u\n#define AOSAR_DEM_NVM_INDICATOR_COUNT 6u")
run_dem(ON)

change("${dtc}" "3u, 0xffu" "1u, 0xffu")
file(REMOVE "${block}" "${slots}")
run_dem(OFF)
multiple_records(0 0 OFF)

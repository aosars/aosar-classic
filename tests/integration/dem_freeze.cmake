# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")
change("${policy}" "${cycle_guard}" "${visible_switch}")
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
check_data_changes(OFF OFF)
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

# Stored candidates follow the existing frame area, even if it is absent.
function(stored_candidates base det)
    file(READ "${keys}" header)
    file(READ "${block}" original)
    math(EXPR version "19 + (1 - (${base} % 2))")
    set(count 2)
    set(bytes 7)
    if(base EQUAL 12)
        set(count 3)
        set(bytes 12)
    endif()
    string(REGEX MATCH "NVM_RECORD ([0-9]+)u" record "${original}")
    math(EXPR length "${CMAKE_MATCH_1} + ${bytes}")
    string(REGEX MATCH "NVM_BYTES ([0-9]+)u" capacity "${original}")
    if(length GREATER CMAKE_MATCH_1)
        change("${block}" "${capacity}" "NVM_BYTES ${length}u")
    endif()
    change("${block}" "${record}" "NVM_RECORD ${length}u")
    string(CONCAT layout "NVM_STATE_VERSION ${version}u\n"
        "#define AOSAR_DEM_NVM_PRESTORE_BASE ${base}u\n"
        "#define AOSAR_DEM_NVM_PRESTORE_BYTES ${bytes}u")
    change("${block}" "NVM_STATE_VERSION ${base}u" "${layout}")
    change("${keys}" "PRESTORE_WIDTH 4u"
        "PRESTORE_WIDTH 4u\n#define AOSAR_DEM_PRESTORE_NVM_COUNT ${count}u")
    if(base EQUAL 11)
        file(READ "${dtc}" before_binding)
        string(CONCAT binding "#define AOSAR_DEM_CLEAR_ALLOWED_COUNT 1u\n"
            "extern const uint16 Aosar_DemClearAllowedIndices[1];")
        set(types "#include \"Std_Types.h\"")
        change("${keys}" "${types}" "${types}\n${binding}")
        file(APPEND "${dtc}"
            "\nconst uint16 Aosar_DemClearAllowedIndices[1] = { 1u };\n")
    endif()
    run_dem(${det})
    accept_config()
    if(base EQUAL 11 OR base EQUAL 12)
        ordered_availability(${det})
    endif()
    if(base EQUAL 11)
        reject_change("${dtc}" "1u, 65535u" "1u, 1u" "${bad}")
        reject_change("${dtc}" "1u, 65535u" "1u, 11u" "${bad}")
        reject_change("${dtc}" "1u, 65535u" "65535u, 1u" "${bad}")
        reject_change("${dtc}" "1u, 65535u" "1u, 2u" "${bad}")
        reject_change("${block}" "PRESTORE_BASE 11u" "PRESTORE_BASE 12u"
            "Invalid Dem prestorage version")
        reject_change("${block}" "PRESTORE_BYTES 7u" "PRESTORE_BYTES 6u"
            "Invalid Dem status storage")
        reject_change("${keys}" "#define AOSAR_DEM_PRESTORE_NVM_COUNT 2u" ""
            "Incomplete Dem nonvolatile prestorage")
        accept_config()
        if(cross)
            reject_target("${keys}" "#define AOSAR_DEM_PRESTORE_NVM_COUNT 2u"
                "#define AOSAR_DEM_PRESTORE_NVM_COUNT 3u"
                "Inconsistent AOSAR_DEM_PRESTORE_NVM_COUNT")
        endif()
        write_input("${dtc}" "${before_binding}")
    endif()
    write_input("${keys}" "${header}")
    write_input("${block}" "${original}")
endfunction()

# Persistent profiles reserve 2 network, 3 supply and 255 user records.
function(multiple_records version record det bytes)
    file(READ "${keys}" original_keys)
    change("${keys}" "FREEZE_BYTES 6u"
        "FREEZE_BYTES ${bytes}u\n#define AOSAR_DEM_FREEZE_MULTIPLE STD_ON")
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
    if(version GREATER 0)
        stored_candidates(${version} ${det})
    endif()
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

# Sparse INDEX order, primary and user records with the same number.
function(configured_records version length det)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    file(READ "${block}" original_block)
    change("${keys}" "FREEZE_BYTES 6u"
        "FREEZE_BYTES 22u\n#define AOSAR_DEM_FREEZE_RECORD_COUNT 7u")
    change("${dtc}" "RECNUM_CALCULATED" "RECNUM_CONFIGURED")
    if(version GREATER 0)
        math(EXPR previous "${version} - 4")
        math(EXPR short "${length} - 23")
        change("${block}" "NVM_BYTES 112u" "NVM_BYTES 128u")
        change("${block}" "NVM_FREEZE_BYTES 11u" "NVM_FREEZE_BYTES 34u")
        change("${block}" "NVM_RECORD ${short}u" "NVM_RECORD ${length}u")
        change("${block}" "STATE_VERSION ${previous}u"
            "STATE_VERSION ${version}u")
    endif()
    run_dem(${det})
    accept_config()
    if(version GREATER 0)
        stored_candidates(${version} ${det})
    endif()
    if(version EQUAL 15)
        foreach(row IN ITEMS "0u, 1u" "0xffu, 1u" "0xfeu, 1u"
                "0x37u, 0u" "0x37u, 3u")
            reject_change("${dtc}" "0x37u, 1u" "${row}" "${bad}")
        endforeach()
        reject_change("${dtc}" "3u, 1u, 1u, TRUE" "4u, 1u, 1u, TRUE" "${bad}")
        reject_change("${dtc}" "RECNUM_CONFIGURED" "RECNUM_CALCULATED"
            "${bad}")
        reject_change("${block}" "STATE_VERSION 15u" "STATE_VERSION 11u"
            "Invalid Dem configured-record version")
        if(cross)
            reject_target("${keys}" "uint8 Trigger;" "uint16 Trigger;"
                "Invalid Dem freeze frame record types")
        endif()

        # Only the user memory is calculated. Trade one validity byte
        # for its second slot and keep the block length unchanged.
        change("${keys}" "FREEZE_BYTES 22u" "FREEZE_BYTES 23u")
        change("${keys}" "FREEZE_RECORD_COUNT 7u"
            "FREEZE_RECORD_COUNT 6u\n#define AOSAR_DEM_FREEZE_MULTIPLE STD_ON")
        set(user "NONE,\n      AOSAR_DEM_TRIGGER_ON_TEST_FAILED, ")
        change("${dtc}" "${user}AOSAR_DEM_FF_RECNUM_CONFIGURED"
            "${user}AOSAR_DEM_FF_RECNUM_CALCULATED")
        run_dem(OFF)
        accept_config()
    endif()
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
    write_input("${block}" "${original_block}")
endfunction()

# Reuse the FDC layout. All records sharing a monitor element must
# use FDC, TFTOC or pending. Keep INDEX, widths and record counts.
function(frame_monitor det)
    foreach(input IN ITEMS policy cycle c keys dtc)
        file(READ "${${input}}" saved_${input})
    endforeach()
    set(guard "#define AOSAR_DEMDTC_CFG_H")
    set(flag "#define AOSAR_DEM_FREEZE_MONITOR_COUNT 3u")
    string(CONCAT settings "${guard}\n${flag}\n#include \"Std_Types.h\"\n"
        "extern const uint16 Aosar_DemFreezeMonitorIndices"
        "[AOSAR_DEM_FREEZE_MONITOR_COUNT];")
    if(det)
        # DTC 2 has a live element only, DTC 1 subscribes to both.
        enable_monitor_data(4 "2u, 1u, 3u, 4u" STD_ON)
        change("${keys}" "EXTENDED_ELEMENT_COUNT 4u" "EXTENDED_ELEMENT_COUNT 6u")
        change("${dtc}" "{ 1u, 1u, 5u }, { 2u, 1u, 5u }"
            "{ 1u, 1u, 5u }, { 1u, 2u, 244u }, { 2u, 1u, 5u }, { 2u, 2u, 244u }")
    else()
        enable_monitor_data(3 "2u, 1u, 4u" STD_ON)
    endif()
    change("${c}" "11u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_STANDARD_REPORTING"
        "11u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM_WITH_MONITOR_DATA")
    change("${keys}" "${guard}" "${settings}")
    foreach(pair IN ITEMS "10 1" "11 1" "40 8" "41 8" "50 32" "51 32")
        string(REPLACE " " ";" parts "${pair}")
        list(GET parts 0 number)
        list(GET parts 1 trigger)
        change("${dtc}" "0x${number}u, ${trigger}u," "0x${number}u, 2u,")
    endforeach()
    file(READ "${dtc}" body)
    set(rows "0u, 2u, 4u")
    string(CONCAT indices "\nconst uint16 Aosar_DemFreezeMonitorIndices"
        "[AOSAR_DEM_FREEZE_MONITOR_COUNT] = { ${rows} };\n")
    write_input("${dtc}" "${body}${indices}")
    run_dem(${det})
    accept_config()
    if(NOT det)
        foreach(trigger IN ITEMS 1 8 32)
            reject_change("${dtc}" "0x51u, 2u," "0x51u, ${trigger}u," "${bad}")
        endforeach()
        foreach(invalid IN ITEMS "0u, 2u, 2u" "0u, 3u, 2u" "0u, 2u, 5u")
            reject_change("${dtc}" "${indices}"
                "\nconst uint16 Aosar_DemFreezeMonitorIndices[3] = { ${invalid} };\n"
                "${bad}")
        endforeach()
        reject_change("${cycle}" "2u, 1u, 4u" "2u, 0u, 4u" "${bad}")
        if(cross)
            reject_target("${keys}" "${flag}"
                "#define AOSAR_DEM_FREEZE_MONITOR_COUNT 4u"
                "Inconsistent AOSAR_DEM_FREEZE_MONITOR_COUNT")
        endif()
        change("${keys}" "${flag}" "#define AOSAR_DEM_FREEZE_MONITOR_COUNT 5u")
        string(REPLACE "${rows}" "0u, 1u, 2u, 3u, 4u" all "${indices}")
        write_input("${dtc}" "${body}${all}")
        run_dem(OFF)
        accept_config()
    endif()
    foreach(input IN ITEMS policy cycle c keys dtc)
        write_input("${${input}}" "${saved_${input}}")
    endforeach()
    accept_config()
endfunction()

# Pair first-only and updating records for each trigger.
function(frame_policies version det)
    file(READ "${keys}" header)
    file(READ "${dtc}" table)
    file(READ "${block}" original_block)
    file(READ "${h}" original_h)
    file(READ "${c}" original_c)
    math(EXPR previous "${version} - 4")
    math(EXPR short "103 + 2 * (${version} - 15)")
    string(CONCAT settings "FREEZE_BYTES 42u\n"
        "#define TEST_FRAME_POLICIES 1u\n"
        "#define AOSAR_DEM_FREEZE_RECORD_COUNT 12u")
    change("${keys}" "FREEZE_BYTES 6u" "${settings}")
    change("${dtc}" "RECNUM_CALCULATED" "RECNUM_CONFIGURED")
    math(EXPR length "${short} + 48")
    change("${block}" "NVM_BYTES 112u" "NVM_BYTES 176u")
    change("${block}" "NVM_FREEZE_BYTES 11u" "NVM_FREEZE_BYTES 59u")
    change("${block}" "NVM_RECORD ${short}u" "NVM_RECORD ${length}u")
    change("${block}" "STATE_VERSION ${previous}u" "STATE_VERSION ${version}u")
    run_dem(${det})
    accept_config()

    # Volatile counters allow both members to report before Init.
    file(READ "${block}" with_counters)
    math(EXPR volatile_length "${length} - 12")
    change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
    change("${block}" "RECORD ${length}u" "RECORD ${volatile_length}u")
    change("${c}" "-1, TRUE }" "-1, FALSE }")
    change("${c}" "TRUE }\n    };" "FALSE }\n    };")
    run_dem(${det})
    stored_candidates(${version} ${det})
    write_input("${block}" "${with_counters}")
    write_input("${c}" "${original_c}")

    # The snapshot owns both thresholds. Storage remains TEST_FAILED.
    enable_fdc()
    change("${dtc}" "ON_FDC_THRESHOLD" "ON_TEST_FAILED")
    change("${keys}" "FREEZE_BYTES 42u"
        "FREEZE_BYTES 50u\n#define TEST_FRAME_THRESHOLD 1u")
    change("${keys}" "FREEZE_RECORD_COUNT 12u" "FREEZE_RECORD_COUNT 14u")
    math(EXPR next "${version} + 2")
    math(EXPR total "${length} + 15")
    change("${block}" "NVM_RECORD ${length}u" "NVM_RECORD ${total}u")
    change("${block}" "NVM_FREEZE_BYTES 59u" "NVM_FREEZE_BYTES 74u")
    change("${block}" "STATE_VERSION ${version}u" "STATE_VERSION ${next}u")
    run_dem(${det})
    accept_config()
    stored_candidates(${next} ${det})
    frame_monitor(${det})
    if(version EQUAL 15)
        reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 0" "${bad}")
        reject_change("${c}" "1500u, 2000u" "1500u, 0u" "${bad}")
        reject_change("${cycle}" "2u, 0u, 1u" "2u, 1u, 1u" "${bad}")
        reject_change("${c}" "STANDARD_REPORTING, AOSAR_DEM_MONITOR_INTERNAL"
            "WITH_MONITOR_DATA, AOSAR_DEM_MONITOR_INTERNAL" "${bad}")
        reject_change("${dtc}" "0x51u, 32u" "0x51u, 48u" "${bad}")
        reject_change("${block}" "NVM_FREEZE_BYTES 74u" "NVM_FREEZE_BYTES 69u"
            "Invalid Dem freeze frame storage")
        accept_config()
    endif()
    write_input("${h}" "${original_h}")
    write_input("${c}" "${original_c}")
    write_input("${keys}" "${header}")
    write_input("${dtc}" "${table}")
    write_input("${block}" "${original_block}")
endfunction()

configured_records(0 0 OFF)

# The same limits can be RAM-only on an unchanged v9 block.
multiple_records(0 0 OFF 269)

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
string(CONCAT prestorage "#define AOSAR_DEM_PRESTORE_EVENT_COUNT 3u\n"
    "#define AOSAR_DEM_PRESTORE_SLOTS 2u\n"
    "#define AOSAR_DEM_PRESTORE_WIDTH 4u")
set(pool "${options}\n${prestorage}")
change("${keys}" "${options}" "${pool}")
run_dem(OFF)
accept_config()
reject_change("${dtc}" "1u, 2u, 65535u" "1u, 1u, 65535u" "${bad}")
reject_change("${dtc}" "1u, 2u, 65535u" "1u, 2u, 13u" "${bad}")
reject_change("${dtc}" "1u, 2u, 65535u" "1u, 2u, 21u" "${bad}")
reject_change("${keys}" "PRESTORE_WIDTH 4u" "PRESTORE_WIDTH 3u" "${bad}")
reject_change("${keys}" "PRESTORE_SLOTS 2u" "PRESTORE_SLOTS 0u"
    "Invalid Dem prestorage dimensions")
accept_config()
if(cross)
    reject_target("${keys}" "#define AOSAR_DEM_PRESTORE_SLOTS 2u"
        "#define AOSAR_DEM_PRESTORE_SLOTS 1u"
        "Inconsistent AOSAR_DEM_PRESTORE_SLOTS")
endif()
file(READ "${block}" with_frames)
write_input("${block}" "${ram_block}")
stored_candidates(9 OFF)
write_input("${block}" "${with_frames}")
stored_candidates(11 OFF)
multiple_records(13 366 OFF 269)
configured_records(15 126 OFF)
frame_policies(15 OFF)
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
file(READ "${block}" with_frames)
write_input("${block}" "${ram_block}")
change("${block}" "STATE_VERSION 9u" "STATE_VERSION 10u")
change("${block}" "NVM_RECORD 92u" "NVM_RECORD 94u")
stored_candidates(10 ON)
write_input("${block}" "${with_frames}")
stored_candidates(12 ON)
multiple_records(14 368 ON 269)
configured_records(16 128 ON)
frame_policies(16 ON)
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
configured_records(0 0 OFF)

change("${dtc}" "3u, 0xffu" "1u, 0xffu")
file(REMOVE "${block}" "${slots}")
run_dem(OFF)

# Blocked TF edges neither allocate a slot nor refresh a stored sample.
file(READ "${cycle}" saved_cycles)
string(CONCAT storage "${cycle_guard}\n#include \"Std_Types.h\"\n"
    "#define AOSAR_DEM_STORAGE_CONDITION_COUNT 1u\n"
    "#define AOSAR_DEM_STORAGE_INITIAL_MASK 0u\n"
    "extern const uint32 Aosar_DemStorageMasks[7];")
change("${policy}" "${cycle_guard}" "${storage}")
file(APPEND "${cycle}"
    "\nconst uint32 Aosar_DemStorageMasks[7] = { 1u, 0u, 1u, 0u, 0u, 0u, 1u };\n")

# Reuse the configured FDC and every-failure rows without an NvM block.
function(storage_records)
    foreach(input IN ITEMS keys dtc h c)
        file(READ "${${input}}" original_${input})
    endforeach()
    enable_fdc()
    change("${dtc}" "ON_FDC_THRESHOLD" "ON_TEST_FAILED")
    change("${dtc}" "RECNUM_CALCULATED" "RECNUM_CONFIGURED")
    string(CONCAT settings "FREEZE_BYTES 50u\n"
        "#define TEST_FRAME_POLICIES 1u\n"
        "#define TEST_FRAME_THRESHOLD 1u\n"
        "#define AOSAR_DEM_FREEZE_RECORD_COUNT 14u")
    change("${keys}" "FREEZE_BYTES 6u" "${settings}")
    run_dem(ON)
    accept_config()

    set(bus "${ecu}/src/CanIf_Cfg.c")
    file(READ "${bus}" fd)
    change("${bus}" "AOSAR_CAN_FD_FLAG | 0x321u" "0x321u")
    change("${keys}" "FREEZE_BYTES 50u" "FREEZE_BYTES 50u\n${prestorage}")
    run_dem(OFF)
    accept_config()
    frame_monitor(OFF)
    write_input("${bus}" "${fd}")
    foreach(input IN ITEMS keys dtc h c)
        write_input("${${input}}" "${original_${input}}")
    endforeach()
endfunction()
storage_records()
multiple_records(0 0 ON 269)
change("${policy}" "${storage}" "${cycle_guard}")
write_input("${cycle}" "${saved_cycles}")

# One candidate per member. A disabled member must release its own
# slot and receive no notification for the surviving member's record.
file(READ "${keys}" old_keys)
file(READ "${dtc}" old_rows)
set(change_rows "const uint16 Aosar_DemDataChangeIndices[4]")
string(CONCAT runtime "${pool}\n#include \"Std_Types.h\"\n#define AOSAR_DEM_DATA_CHANGE_COUNT 4u\n"
    "extern ${change_rows};")
change("${keys}" "${options}" "${runtime}")
file(APPEND "${dtc}" "\n${change_rows} = { 0u, 1u, 2u, 4u };\n")
set(dynamic "${cycle_guard}\n#define AOSAR_DEM_EVENT_AVAILABILITY STD_ON")
change("${policy}" "${cycle_guard}" "${dynamic}")
run_dem(ON)
accept_config()
write_input("${keys}" "${old_keys}")
write_input("${dtc}" "${old_rows}")
change("${policy}" "${dynamic}" "${cycle_guard}")

multiple_records(0 0 OFF 269)

# Give the final RAM profile a full byte of network record numbers and
# room for a second primary DTC. Persistent layouts keep their old sizes.
change("${dtc}" "1u, 0xffu" "2u, 0xffu")
change("${dtc}" "{ 2u, 3u," "{ 255u, 3u,")
change("${dtc}" "0xf1a1u, 2u, 1u" "0xf1a1u, 255u, 1u")
change("${dtc}" "0xf1a1u, 3u, 2u" "0xf1a1u, 256u, 2u")
change("${dtc}" "0x123u, 5u, 1u" "0x123u, 258u, 1u")
change("${dtc}" "0xf1a1u, 14u, 1u" "0xf1a1u, 267u, 1u")
multiple_records(0 0 OFF 522)

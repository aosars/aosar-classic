# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

set(suite dem_policy)
include("${CMAKE_CURRENT_LIST_DIR}/dem/status.cmake")

set(bad "Invalid native Dem configuration")
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 112u")
string(CONCAT aging "#define AOSAR_DEM_NVM_RECORD 86u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 4u\n"
    "#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u")
change("${block}" "${shutdown}" "${aging}")
run_dem(OFF)
configure_cross()
accept_config()
reject_change("${dtc}" "1u, 0u, 2u" "0u, 0u, 2u" "${bad}")
reject_change("${dtc}" "3u, 2u, 1u" "4u, 2u, 1u" "${bad}")
reject_change("${dtc}" "3u, 2u, 1u" "5u, 2u, 1u" "${bad}")
reject_change("${dtc}" "3u, 2u, 1u" "3u, 3u, 1u" "${bad}")
reject_change("${dtc}" "3u, 2u, 1u" "3u, 2u, 0u" "${bad}")
reject_change("${dtc}" "AgingLayoutId = 0x12345678u"
    "AgingLayoutId = 0x12345679u" "${bad}")
reject_change("${block}" "AGING_COUNT 3u" "AGING_COUNT 2u"
    "Invalid Dem aging storage")
accept_config()
if(cross)
    foreach(flag IN ITEMS TESTED NOT_FAILED CLEAR_TFSLC)
        set(name "AOSAR_DEM_AGING_${flag}")
        reject_target("${keys}" "#define ${name} TRUE" "#define ${name} FALSE"
            "Inconsistent ${name}" repeat)
    endforeach()
    reject_target("${keys}" "#define AOSAR_DEM_AGING_TESTED TRUE"
        "#define AOSAR_DEM_AGING_TESTED 2u" "Invalid Dem aging policy")
    reject_target("${keys}" "uint8 Threshold;" "uint16 Threshold;"
        "Invalid Dem aging types")
endif()

# Add ordinary lamps to the same block. Keep both memory origins on FD.
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
string(CONCAT lamps "#define AOSAR_DEM_NVM_RECORD 98u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 5u\n"
    "#define AOSAR_DEM_NVM_IMMEDIATE_COUNT 2u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u\n"
    "#define AOSAR_DEM_NVM_INDICATOR_COUNT 6u")
change("${block}" "${aging}" "${lamps}")
accept_config()
check_uds_changes(general)
run_dem(OFF)
run_dem(ON)
reject_change("${cycle}" "0u, 7u, 255u" "0u, 7u, 7u" "${bad}")
reject_change("${cycle}" "0u, 1u, AOSAR" "0u, 0u, AOSAR" "${bad}")
reject_change("${cycle}" "6u, 2u, AOSAR" "7u, 2u, AOSAR" "${bad}")
reject_change("${cycle}" "6u, 2u, AOSAR" "6u, 3u, AOSAR" "${bad}")
reject_change("${cycle}" "SLOW_FLASH, 255u" "SLOW_FLASH, 0u" "${bad}")
reject_change("${cycle}" "INDICATOR_BLINK_CONT" "INDICATOR_OFF" "${bad}")
reject_change("${block}" "INDICATOR_COUNT 6u" "INDICATOR_COUNT 5u"
    "Invalid Dem indicator storage")
reject_change("${block}" "VERSION 5u" "VERSION 4u" "Invalid Dem cycle storage")
reject_change("${block}" "NVM_RECORD 98u" "NVM_RECORD 97u"
    "Invalid Dem status storage")
accept_config()
if(cross)
    reject_target("${policy}" "    uint8 HealingThreshold;"
        "    uint16 HealingThreshold;" "Invalid Dem indicator types")
endif()

# DMC v5 also supports a shutdown-only record without aging or first flags.
string(CONCAT deferred "#define AOSAR_DEM_NVM_RECORD 83u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 5u\n"
    "#define AOSAR_DEM_NVM_INDICATOR_COUNT 6u")
change("${block}" "${lamps}" "${deferred}")
accept_config()
run_dem(OFF)

# Deferred FDC admission without an immediate array. Exercise both ends
# of the aging threshold range while retaining testFailedSinceLastClear.
string(CONCAT relaxed "#define AOSAR_DEM_NVM_RECORD 84u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 4u\n"
    "#define AOSAR_DEM_NVM_AGING_COUNT 3u")
change("${block}" "${deferred}" "${relaxed}")
foreach(flag IN ITEMS TESTED NOT_FAILED CLEAR_TFSLC)
    change("${keys}" "AGING_${flag} TRUE" "AGING_${flag} FALSE")
endforeach()
change("${dtc}" "0u, 0u, 2u" "0u, 0u, 255u")
change("${dtc}" "1u, 0u, 2u" "1u, 0u, 1u")
# A reduced limit can admit a code after either a reset or a pass.
file(READ "${dtc}" before_limit)
change("${dtc}" "ON_TEST_FAILED" "ON_CONFIRMED")
change("${ecu}/src/CanIf_Cfg.c" ".CanId = AOSAR_CAN_FD_FLAG | 0x321u"
    ".CanId = 0x321u")
accept_config()
run_dem(OFF)
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
write_input("${dtc}" "${before_limit}")
enable_fdc()
accept_config()
reject_change("${c}" "1500u, 2000u" "1500u, 0u" "${bad}")
reject_change("${c}" "-1, TRUE, 2" "-1, TRUE, 0" "${bad}")
# Retain event 2's counter when aging cycle 0 ends. Reach FDC on the
# first step and cross it again on the way down. The timer can also
# stay above its trigger for another tick before failing.
change("${cycle}" "2u, 0u, 1u, FALSE" "2u, 1u, 1u, FALSE")
change("${c}" "TRUE, -1, TRUE, 2" "FALSE, 0, TRUE, 1")
change("${c}" "2500u, 1500u" "4500u, 1500u")
accept_config()
run_dem(OFF)

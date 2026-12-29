# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

set(status ON)
set(suite dem_status)
include("${CMAKE_CURRENT_LIST_DIR}/dem/fixture.cmake")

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

run_dem(OFF)
configure_cross()
accept_config()
set(bad "Invalid native Dem configuration")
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

# The same ECU changes storage strategy and CAN format without a clean build.
change("${block}" "${shutdown}" "${first}")
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")
accept_config()
reject_change("${dtc}" "1u, 3u };" "1u, 1u };" "${bad}")
reject_change("${dtc}" "1u, 3u };" "1u, 4u };" "${bad}")
reject_change("${dtc}" "0x12345678u" "0x12345679u" "${bad}")
reject_change("${block}" "NVM_RECORD 73u" "NVM_RECORD 72u"
    "Invalid immediate Dem storage")
accept_config()
run_dem(OFF)
run_dem(ON)

# Store counter and timer threshold crossings in different DTCs.
file(READ "${c}" saved_c)
file(READ "${h}" saved_h)
file(READ "${dtc}" saved_dtc)
string(CONCAT fdc "#define DEM_CFG_H\n"
    "#define AOSAR_DEM_COUNTER_FDC STD_ON\n"
    "#define AOSAR_DEM_TIME_FDC STD_ON")
change("${h}" "#define DEM_CFG_H" "${fdc}")
change("${c}" "-1, TRUE }" "-1, TRUE, 2 }")
change("${c}" "TRUE }\n    };" "TRUE, 0 }\n    };")
change("${c}" "2500u, 1500u" "2500u, 1500u, 2000u")
change("${dtc}" "1u, 3u };" "0u, 1u };")
change("${dtc}" "ON_TEST_FAILED" "ON_FDC_THRESHOLD")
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

# Drop both optional bindings. A RAM-only event still has UDS state.
file(REMOVE "${block}" "${slots}" "${dtc}" "${keys}")
change("${policy}" "HAS_DTCS   STD_ON" "HAS_DTCS STD_OFF")
accept_config()
reject_change("${policy}" "HAS_DTCS STD_OFF" "HAS_DTCS STD_ON"
    "Missing Dem DTC table")
accept_config()

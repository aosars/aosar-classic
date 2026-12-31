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

# Two equally ranked codes compete with a higher-priority arrival.
function(set_priorities)
    change("${keys}" "ATTRIBUTE_COUNT 2u" "ATTRIBUTE_COUNT 3u")
    change("${dtc}" "{ 0u, 1u }," "{ 0u, 255u },")
    change("${dtc}" "{ 1u, 255u } };" "{ 1u, 255u }, { 0u, 1u } };")
    change("${dtc}" "0xfffffeu, 0u" "0xfffffeu, 2u")
endfunction()

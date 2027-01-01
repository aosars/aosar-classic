# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

set(status OFF)
set(suite dem)
include("${CMAKE_CURRENT_LIST_DIR}/dem/fixture.cmake")

# Exercise shared and independent report paths without relying on table order.
function(split_reports)
    set(split_events ON)
    # Known exclusions do not add debounce slots or change the DMC block.
    file(READ "${h}" before_h)
    file(READ "${c}" before_c)
    string(CONCAT excluded "#include \"events.h\"\n"
        "#define AOSAR_DEM_UNAVAILABLE_EVENT_COUNT 2u\n"
        "extern const uint16 Aosar_DemUnavailableEvents[2];")
    change("${h}" "#include \"events.h\"" "${excluded}")
    file(APPEND "${c}" "\nconst uint16 Aosar_DemUnavailableEvents[2] = { 4u, 22u };\n")
    change("${sm}" "BusOffEvent = 1u" "BusOffEvent = 2u")
    run_dem(OFF)
    change("${sm}" "BusOffEvent = 2u" "BusOffEvent = 1u")
    write_input("${h}" "${before_h}")
    write_input("${c}" "${before_c}")
endfunction()

run_dem(OFF)
split_reports()
configure_cross()
accept_config()
set(bad "Invalid native Dem configuration")
reject_change("${c}" "2u, 0u, AOSAR" "1u, 0u, AOSAR" "${bad}")
reject_change("${c}" "13u, 0u, AOSAR" "13u, 1u, AOSAR" "${bad}")
reject_change("${c}" "TRUE, -1, TRUE" "FALSE, -1, TRUE" "${bad}")
change("${c}" "TRUE, 0, TRUE, -1" "TRUE, 32767, TRUE, -32768")
accept_config()
change("${c}" "TRUE, 32767, TRUE, -32768" "TRUE, 0, TRUE, -1")
reject_change("${sm}" "BusOffEvent = 1u" "BusOffEvent = 65535u"
    "Invalid CanSM Dem event")
reject_change("${slots}" "21u, 4u" "21u, 3u" "${bad}")
reject_change("${slots}" "21u, 4u" "20u, 4u" "${bad}")
reject_change("${block}" "NVM_BYTES 32u" "NVM_BYTES 25u"
    "Invalid Dem NvM block")
reject_change("${block}" "NVM_ID 42u" "NVM_ID 1u" "Invalid Dem NvM block")
reject_change("${h}" "(500u * 2u)" "0u" "Invalid Dem main period")
foreach(module IN ITEMS DEM NVM)
    set(key "${module}_DEV_ERROR_DETECT")
    string(CONCAT override "#define DEM_CFG_H\n#undef ${key}\n"
        "#define ${key} STD_ON")
    reject_change("${h}" "#define DEM_CFG_H" "${override}"
        "Invalid ${key} override")
    if(cross)
        reject_target("${h}" "#define DEM_CFG_H" "${override}"
            "Invalid ${key} override")
    endif()
endforeach()
accept_config()
if(cross)
    reject_target("${ecu}/include/CanSM_Cfg.h"
        "#define CANSM_DEM_SUPPORT STD_ON" "#define CANSM_DEM_SUPPORT STD_OFF"
        "Inconsistent CANSM_DEM_SUPPORT" repeat)
    reject_target("${block}" "#define AOSAR_DEM_NVM_BYTES 32u"
        "#define AOSAR_DEM_NVM_BYTES 31u"
        "Inconsistent AOSAR_DEM_NVM_BYTES" repeat)
    reject_target("${h}" "#define AOSAR_DEM_MAIN_PERIOD_US (500u * 2u)"
        "#define AOSAR_DEM_MAIN_PERIOD_US 999u"
        "Inconsistent AOSAR_DEM_MAIN_PERIOD_US")
endif()
run_dem(ON)
change("${h}" "(500u * 2u)" "99991u")
change("${c}" "2500u, 1500u" "3600000000u, 3599999999u")
run_dem(OFF)
change("${c}" "3600000000u, 3599999999u" "2500u, 1500u")
change("${h}" "99991u" "(500u * 2u)")

# Repeat the application path as CAN FD in the same build directory.
change("${ecu}/src/CanIf_Cfg.c" ".CanId = 0x321u"
    ".CanId = AOSAR_CAN_FD_FLAG | 0x321u")

# V3 carries two cycles, seven events and one first-occurrence flag.
change("${block}" "NVM_BYTES 32u" "NVM_BYTES 72u")
string(CONCAT layout "#define AOSAR_DEM_NVM_RECORD 70u\n"
    "#define AOSAR_DEM_NVM_STATE_VERSION 3u\n"
    "#define AOSAR_DEM_NVM_CYCLES 2u\n#define AOSAR_DEM_NVM_EVENTS 7u\n"
    "extern const uint32 Aosar_DemNvMLayoutId;")
change("${block}" "#define AOSAR_DEM_NVM_RECORD 26u" "${layout}")
file(APPEND "${slots}"
    "\nconst uint32 Aosar_DemNvMLayoutId = AOSAR_DEM_NVM_CONFIG;\n")
accept_config()
# An ECU cannot grant a counter client ownership, even with STD_OFF.
set(ownership_error "DEM_OWNS_BLOCK is internal to Dem")
reject_change("${h}" "#define DEM_CFG_H"
    "#define DEM_CFG_H\n#define DEM_OWNS_BLOCK STD_OFF" "${ownership_error}")
accept_config()
reject_change("${block}" "NVM_RECORD 70u" "NVM_RECORD 68u"
    "Invalid shared Dem image")
run_dem(OFF)
split_reports()

# In counter-only mode the application owns the ordered entries.
file(READ "${block}" shared)
change("${block}" "NVM_BYTES 72u" "NVM_BYTES 80u")
change("${block}" "NVM_RECORD 70u" "NVM_RECORD 75u")
change("${block}" "STATE_VERSION 3u"
    "STATE_VERSION 9u\n#define AOSAR_DEM_NVM_ENTRY_COUNT 2u")
accept_config()
if(cross)
    set(version "#define AOSAR_DEM_NVM_STATE_VERSION 9u")
    reject_target("${block}" "${version}"
        "${version}\n#define DEM_OWNS_BLOCK STD_OFF"
        "${ownership_error}" repeat)
endif()
reject_change("${block}" "#define AOSAR_DEM_NVM_STATE_VERSION 9u"
    "enum { AOSAR_DEM_NVM_STATE_VERSION = 9u };"
    "Ordered Dem entries require a version without separate flags")
reject_change("${block}" "NVM_RECORD 75u" "NVM_RECORD 74u"
    "Invalid shared Dem image")
run_dem(OFF)
change("${block}" "STATE_VERSION 9u" "STATE_VERSION 10u")
change("${block}" "NVM_RECORD 75u" "NVM_RECORD 77u")
accept_config()
reject_change("${block}" "NVM_RECORD 77u" "NVM_RECORD 76u"
    "Invalid shared Dem image")
run_dem(OFF)
# Two validity bytes and one sample belong to the external status owner.
change("${block}" "STATE_VERSION 10u"
    "STATE_VERSION 12u\n#define AOSAR_DEM_NVM_FREEZE_BYTES 3u")
change("${block}" "NVM_RECORD 77u" "NVM_RECORD 80u")
accept_config()
reject_change("${block}" "NVM_RECORD 80u" "NVM_RECORD 79u"
    "Invalid shared Dem image")
run_dem(OFF)
change("${block}" "STATE_VERSION 12u" "STATE_VERSION 11u")
change("${block}" "NVM_RECORD 80u" "NVM_RECORD 78u")
run_dem(OFF)
change("${block}" "NVM_BYTES 80u" "NVM_BYTES 84u")
change("${block}" "NVM_FREEZE_BYTES 3u" "NVM_FREEZE_BYTES 4u")
change("${block}" "STATE_VERSION 11u" "STATE_VERSION 13u")
change("${block}" "NVM_RECORD 78u" "NVM_RECORD 79u")
run_dem(OFF)
change("${block}" "STATE_VERSION 13u" "STATE_VERSION 14u")
change("${block}" "NVM_RECORD 79u" "NVM_RECORD 81u")
reject_change("${block}" "NVM_RECORD 81u" "NVM_RECORD 80u"
    "Invalid shared Dem image")
run_dem(OFF)
# Two sparse records. A counter client must preserve the validity bytes.
change("${block}" "NVM_FREEZE_BYTES 4u" "NVM_FREEZE_BYTES 6u")
change("${block}" "STATE_VERSION 14u" "STATE_VERSION 15u")
run_dem(OFF)
change("${block}" "NVM_RECORD 81u" "NVM_RECORD 83u")
change("${block}" "STATE_VERSION 15u" "STATE_VERSION 16u")
run_dem(OFF)
# One cycle byte per DTC in addition to the sparse record flags.
change("${block}" "NVM_BYTES 84u" "NVM_BYTES 88u")
change("${block}" "NVM_FREEZE_BYTES 6u" "NVM_FREEZE_BYTES 8u")
change("${block}" "STATE_VERSION 16u" "STATE_VERSION 17u")
run_dem(OFF)
change("${block}" "NVM_RECORD 83u" "NVM_RECORD 85u")
change("${block}" "STATE_VERSION 17u" "STATE_VERSION 18u")
reject_change("${block}" "STATE_VERSION 18u" "STATE_VERSION 19u"
    "Invalid Dem entry storage")
run_dem(OFF)
# A counter-only client must preserve an occupied candidate as well.
change("${block}" "NVM_RECORD 85u" "NVM_RECORD 88u")
string(CONCAT stored "STATE_VERSION 20u\n"
    "#define AOSAR_DEM_NVM_PRESTORE_BASE 18u\n"
    "#define AOSAR_DEM_NVM_PRESTORE_BYTES 3u")
change("${block}" "STATE_VERSION 18u" "${stored}")
reject_change("${block}" "PRESTORE_BASE 18u" "PRESTORE_BASE 17u"
    "Invalid Dem prestorage version")
reject_change("${block}" "NVM_RECORD 88u" "NVM_RECORD 87u"
    "Invalid shared Dem image")
run_dem(OFF)
function(opaque_external base version record length)
    file(READ "${block}" original)
    string(CONCAT layout "NVM_STATE_VERSION ${version}u\n"
        "#define AOSAR_DEM_NVM_EXTERNAL_BASE ${base}u\n"
        "#define AOSAR_DEM_NVM_EXTERNAL_BYTES 4u")
    change("${block}" "NVM_STATE_VERSION ${base}u" "${layout}")
    change("${block}" "NVM_RECORD ${record}u" "NVM_RECORD ${length}u")
    change("${block}" "NVM_BYTES 88u" "NVM_BYTES 92u")
    run_dem(OFF)

    # An opaque peak section still counts towards the shared minimum.
    math(EXPR saved "${version} + 2")
    math(EXPR total "${length} + 14")
    change("${block}" "STATE_VERSION ${version}u"
        "STATE_VERSION ${saved}u\n#define AOSAR_DEM_NVM_FDC_BASE ${version}u")
    change("${block}" "NVM_BYTES 92u" "NVM_BYTES 106u")
    change("${block}" "NVM_RECORD ${length}u" "NVM_RECORD ${total}u")
    if(version EQUAL 22)
        reject_change("${block}" "NVM_RECORD 106u" "NVM_RECORD 105u"
            "Invalid shared Dem image")
    endif()
    run_dem(OFF)

    # Even without status support the owner must preserve every tail.
    if(version EQUAL 22)
        set(stride 5)
    else()
        set(stride 3)
    endif()
    math(EXPR new "${saved} + 2")
    math(EXPR size "${total} + 2 * ${stride}")
    math(EXPR bytes "106 + 2 * ${stride}")
    string(CONCAT storage "STATE_VERSION ${new}u\n"
        "#define AOSAR_DEM_NVM_CYCLE_BASE ${saved}u\n"
        "#define AOSAR_DEM_NVM_CYCLE_STRIDE ${stride}u")
    change("${block}" "STATE_VERSION ${saved}u" "${storage}")
    change("${block}" "NVM_BYTES 106u" "NVM_BYTES ${bytes}u")
    change("${block}" "NVM_RECORD ${total}u" "NVM_RECORD ${size}u")
    if(version EQUAL 22)
        reject_change("${block}" "NVM_RECORD 116u" "NVM_RECORD 115u"
            "Invalid shared Dem image")
        reject_change("${block}" "CYCLE_STRIDE 5u" "CYCLE_STRIDE 4u"
            "Invalid Dem cycle counter layout")
    endif()
    run_dem(OFF)
    write_input("${block}" "${original}")
endfunction()
opaque_external(20 22 88 92)
change("${block}" "NVM_RECORD 88u" "NVM_RECORD 86u")
change("${block}" "STATE_VERSION 20u" "STATE_VERSION 19u")
change("${block}" "PRESTORE_BASE 18u" "PRESTORE_BASE 17u")
run_dem(OFF)
opaque_external(19 21 86 90)
write_input("${block}" "${shared}")
accept_config()

# The configurator omits the slots array when only other state is stored.
# A persistent counter must still have a slot. No backend is linked here.
change("${block}" "NVM_COUNT 3u" "NVM_COUNT 0u")
change("${block}" "NVM_RECORD 70u" "NVM_RECORD 58u")
reject_config("${bad}")
change("${c}" "-1, TRUE }" "-1, FALSE }")
reject_config("${bad}")
change("${c}" "TRUE }\n    };" "FALSE }\n    };")
set(monitor_only ON)
run_dem(OFF)
accept_config()

# An ordered state owner also needs no counter client or block backend.
file(READ "${block}" empty_slots)
change("${block}" "NVM_RECORD 58u" "NVM_RECORD 63u")
change("${block}" "STATE_VERSION 3u"
    "STATE_VERSION 9u\n#define AOSAR_DEM_NVM_ENTRY_COUNT 2u")
run_dem(OFF)
accept_config()
write_input("${block}" "${empty_slots}")

# Keep just the monitor-internal events. Switch both builds to a volatile
# ECU with no Com or CanSM reports and no counter or timer arrays.
foreach(file IN ITEMS include/Com_Cfg.h include/CanSM_Cfg.h
        src/Com_Cfg.c src/CanSM_Cfg.c)
    configure_file("${profile}/${file}" "${ecu}/${file}" COPYONLY)
endforeach()
set(events "${ecu}/include/events.h")
change("${events}" "EVENT_COUNT           7u" "EVENT_COUNT 2u")
change("${events}" "COUNTER_CLASS_COUNT   2u" "COUNTER_CLASS_COUNT 0u")
change("${events}" "TIME_CLASS_COUNT      1u" "TIME_CLASS_COUNT 0u")
change("${block}" "NVM_EVENTS 7u" "NVM_EVENTS 2u")
change("${block}" "NVM_RECORD 58u" "NVM_RECORD 33u")
run_dem(OFF)
accept_config()
file(REMOVE "${block}" "${slots}")
run_dem(OFF)
accept_config()

# One synchronous reader without UDS status, debounce classes or storage.
configure_file("${fixture}/Dem_Externals.h"
    "${ecu}/include/Dem_Externals.h" COPYONLY)
change("${h}" "#define DEM_CFG_H"
    "#define DEM_CFG_H\n#define AOSAR_DEM_MONITOR_FDC_COUNT 1u")
change("${c}" "65535u, AOSAR_DEM_NO_CLASS" "65535u, 0u")
run_dem(OFF)
accept_config()

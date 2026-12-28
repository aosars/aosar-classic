# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/ecu_checks.cmake")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/selected[01]/ecu")
set(fixture "${CMAKE_CURRENT_LIST_DIR}/dem/native")
set(profile "${root}/config/host")
foreach(dir IN ITEMS include src)
    file(GLOB inputs RELATIVE "${profile}" "${profile}/${dir}/*")
    foreach(input IN LISTS inputs)
        configure_file("${profile}/${input}" "${ecu}/${input}" COPYONLY)
    endforeach()
endforeach()
configure_file("${fixture}/../events.h" "${ecu}/include/events.h" COPYONLY)
foreach(module IN ITEMS Dem DemNvM)
    configure_file("${fixture}/Aosar_${module}_Cfg.c"
        "${ecu}/src/Aosar_${module}_Cfg.c" COPYONLY)
endforeach()
set(h "${ecu}/include/Dem_Cfg.h")
set(c "${ecu}/src/Aosar_Dem_Cfg.c")
set(block "${ecu}/include/Aosar_DemNvM_Cfg.h")
set(slots "${ecu}/src/Aosar_DemNvM_Cfg.c")
configure_file("${fixture}/Dem_Cfg.h" "${h}" COPYONLY)
configure_file("${fixture}/Aosar_DemNvM_Cfg.h" "${block}" COPYONLY)
file(READ "${block}" layout)
string(REGEX REPLACE "  +" " " layout "${layout}")
file(WRITE "${block}" "${layout}")
change("${ecu}/include/CanSM_Cfg.h" "CANSM_DEM_SUPPORT      STD_OFF"
    "CANSM_DEM_SUPPORT STD_ON")
change("${ecu}/include/Com_Cfg.h" "#define COM_CFG_H"
    "#define COM_CFG_H\n#define COM_TX_TIMEOUT_DEM STD_ON")
change("${ecu}/src/Com_Cfg.c" ".TimeoutTicks = 7u,"
    ".TimeoutEvent = 1u, .TimeoutTicks = 7u,")
set(sm "${ecu}/src/CanSM_Cfg.c")
change("${sm}" ".Handle =" ".BusOffEvent = 1u, .Handle =")
set(configure "${CMAKE_COMMAND}" -G Ninja -S "${root}"
    "-DCMAKE_C_COMPILER=${compiler}" -DBUILD_TESTING=OFF
    "-DAOSAR_CONFIG_DIR=${ecu}" "-DAOSAR_TRUSTED_CONFIG_DIR=${ecu}"
    -DAOSAR_ENABLE_DEM=ON)
set(check "${CMAKE_COMMAND}" --build native --target aosar_check_config)

function(run_dem det)
    execute_process(COMMAND ${configure} -B native
        "-DCMAKE_PROJECT_INCLUDE=${fixture}/binding.cmake"
        "-DAOSAR_DEM_DEV_ERROR_DETECT=${det}"
        "-DTEST_MONITOR_ONLY=${monitor_only}"
        "-DTEST_SPLIT_EVENTS=${split_events}"
        "-DAOSAR_NVM_DEV_ERROR_DETECT=${det}" COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build native
        --target dem_binding COMMAND_ERROR_IS_FATAL ANY)
    set(app "${CMAKE_CURRENT_BINARY_DIR}/native/dem_binding")
    execute_process(COMMAND "${app}" COMMAND_ERROR_IS_FATAL ANY)
    if(det)
        execute_process(COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=${app}"
            -DSUITE=dem -P "${root}/tests/check_stop.cmake"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()

# Exercise shared and independent report paths without relying on table order.
function(split_reports)
    set(split_events ON)
    change("${sm}" "BusOffEvent = 1u" "BusOffEvent = 2u")
    run_dem(OFF)
    change("${sm}" "BusOffEvent = 2u" "BusOffEvent = 1u")
endfunction()

run_dem(OFF)
split_reports()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set(memmap "${CMAKE_CURRENT_BINARY_DIR}/native/adapters/host/memmap")
    set(flags "$ENV{CFLAGS} -DTEST_COM_TARGET")
    execute_process(COMMAND ${configure} -B cross -DCMAKE_SYSTEM_NAME=Generic
        "-DAOSAR_MEMMAP_DIR=${memmap}"
        "-DAOSAR_DET_PLATFORM_DIR=${root}/adapters/host"
        "-DCMAKE_C_FLAGS=${flags} -I\"${root}/adapters/host/include\""
        COMMAND_ERROR_IS_FATAL ANY)
    set(cross "${CMAKE_COMMAND}" --build cross --target aosar_dem aosar_cansm)
endif()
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
reject_change("${block}" "NVM_RECORD 70u" "NVM_RECORD 68u"
    "Invalid shared Dem image")
run_dem(OFF)
split_reports()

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

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.25)

include("${CMAKE_CURRENT_LIST_DIR}/../ecu_checks.cmake")
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/selected[01]/ecu")
set(fixture "${CMAKE_CURRENT_LIST_DIR}/native")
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
    -DAOSAR_ENABLE_DEM=ON "-DAOSAR_ENABLE_DEM_STATUS=${status}")
set(check "${CMAKE_COMMAND}" --build native --target aosar_check_config)

# The Dem suites use distinct working trees and the same base ECU.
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
    # Only suites with a named stop contract accept error scenarios.
    if(det AND DEFINED suite)
        execute_process(COMMAND "${CMAKE_COMMAND}" "-DPROGRAM=${app}"
            -DSUITE=${suite} -P "${root}/tests/check_stop.cmake"
            COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()

macro(configure_cross)
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(memmap "${CMAKE_CURRENT_BINARY_DIR}/native/adapters/host/memmap")
        set(flags "$ENV{CFLAGS} -DTEST_COM_TARGET")
        execute_process(COMMAND ${configure} -B cross
            -DCMAKE_SYSTEM_NAME=Generic
            "-DAOSAR_MEMMAP_DIR=${memmap}"
            "-DAOSAR_DET_PLATFORM_DIR=${root}/adapters/host"
            "-DCMAKE_C_FLAGS=${flags} -I\"${root}/adapters/host/include\""
            COMMAND_ERROR_IS_FATAL ANY)
        set(cross "${CMAKE_COMMAND}" --build cross --target
            aosar_dem aosar_cansm)
    endif()
endmacro()

# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Use an ordinary directory name with literal brackets. The Dem table and
# backdated header edits must be checked in the selected directory.
set(ecu "${CMAKE_CURRENT_BINARY_DIR}/selected[01]/dem")
include("${CMAKE_CURRENT_LIST_DIR}/com_ecu.cmake")
set(events "${ecu}/include/Dem_Cfg.h")
set(api "${ecu}/include/Dem.h")
set(source "${ecu}/src/Aosar_Dem_Cfg.c")
set(profile "${ecu}/include/events.h")
configure_file("${root}/tests/support/dem/Dem.h" "${api}" COPYONLY)
change("${api}" "#define DEM_H" "#define DEM_H\n#define AOSAR_TEST_DEM_CFG")
change("${header}" "COM_RX_TIMEOUT_DEM STD_OFF"
    "COM_RX_TIMEOUT_DEM STD_ON\n#define COM_TX_TIMEOUT_DEM STD_ON")
change("${header}" "AOSAR_HOST_TX_RETRY STD_OFF" "AOSAR_HOST_TX_RETRY STD_ON")
configure_file("${CMAKE_CURRENT_LIST_DIR}/dem/events.h" "${profile}" COPYONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/dem/Aosar_Dem_Cfg.c"
    "${source}" COPYONLY)
change("${events}" "#define DEM_CFG_H"
    "#define DEM_CFG_H\n#include \"events.h\"")
accept_config()

# ECUC_Com_10047. The Dem table has a seventh, unrelated SWC event.
# Check its key but do not impose Com reporting rules on it.
set(invalid "Invalid Dem event ID")
set(bad "Missing or ineligible Com timeout event")
set(battery "1u, 0u, AOSAR_DEM_KIND_BSW")
set(swc "1u, 0u, AOSAR_DEM_KIND_SWC")
reject_change("${source}" "{ 1u," "{ 0u," "${invalid} 0")
reject_change("${source}" "{ 2u," "{ 1u," "${invalid} 1")
reject_change("${source}" "{ 2u," "{ 48u," "${invalid} 47")
change("${source}" "{ 65535u," "{ 65534u,")
reject_config("${bad} 65535")
reject_config("${bad} 65535")
change("${source}" "{ 65534u," "{ 65535u,")
check_events(65535 50)

# Battery Rx and Command Tx share event 1. Event 50 remains in the
# adapter but no longer belongs to Com, so its reporting type is free.
file(READ "${table}" original_table)
file(READ "${source}" original_source)
set(symbol "DemConf_DemEventParameter")
change("${table}" "    ${symbol}_CommandByte,\n" "")
change("${header}" "COM_TIMEOUT_EVENT_COUNT 6u" "COM_TIMEOUT_EVENT_COUNT 5u")
change("${table}" ".TimeoutEvent = ${symbol}_CommandByte,"
    ".TimeoutEvent = ${symbol}_BatteryVoltage,")
set(byte "50u, 0u, AOSAR_DEM_KIND_BSW, AOSAR_DEM")
change("${source}" "${byte}_STANDARD_REPORTING" "${byte}_WITH_MONITOR_DATA")
check_events(65535 1 -DTEST_REDUCED_TX)
reject_change("${source}" "${battery}" "${swc}" "${bad} 1")
check_events(65535 1 -DTEST_REDUCED_TX)

# Without an explicit list each direction must independently require
# the shared BSW event, even when the other direction stops reporting.
file(READ "${header}" shared_header)
change("${header}" "#define COM_TIMEOUT_EVENT_COUNT 5u" "")
accept_config()
reject_change("${source}" "${battery}, AOSAR_DEM_STANDARD_REPORTING"
    "${battery}, AOSAR_DEM_WITH_MONITOR_DATA" "${bad} 1")
accept_config()
foreach(side IN ITEMS RX TX)
    set(key "COM_${side}_TIMEOUT_DEM")
    change("${header}" "${key} STD_ON" "${key} STD_OFF")
    accept_config()
    reject_change("${source}" "${battery}" "${swc}" "${bad} 1")
    accept_config()
    change("${header}" "${key} STD_OFF" "${key} STD_ON")
endforeach()
write_input("${header}" "${shared_header}")
check_events(65535 1 -DTEST_REDUCED_TX)
write_input("${table}" "${original_table}")
change("${header}" "COM_TIMEOUT_EVENT_COUNT 5u" "COM_TIMEOUT_EVENT_COUNT 6u")
reject_config("${bad} 50")
write_input("${source}" "${original_source}")
check_events(65535 50)

# The configurator's application supplies its own copy of the adapter.
# Keep the standalone build above independent of this link test.
set(hook "${CMAKE_CURRENT_BINARY_DIR}/app.cmake")
file(WRITE "${hook}" "# Copyright 2026 AOSAR\n"
    "# SPDX-License-Identifier: Apache-2.0\n"
    "cmake_language(DEFER CALL target_sources aosar_host_config\n"
    "    PRIVATE \"${source}\")\n")
execute_process(COMMAND ${configure} -B linked
    "-DCMAKE_PROJECT_aosar_classic_INCLUDE=${hook}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build linked
    --target aosar_check_config COMMAND_ERROR_IS_FATAL ANY)
change("${source}" "3, -2, 1u, 1u" "3, -2, 0u, 1u")
reject(linked aosar_check_config "${bad} 48")
change("${source}" "3, -2, 0u, 1u" "3, -2, 1u, 1u")
execute_process(COMMAND "${CMAKE_COMMAND}" --build linked
    --target aosar_check_config COMMAND_ERROR_IS_FATAL ANY)

# Reject one wrong contract at a time. Check the same two owners
# without an explicit list.
function(check_owners)
    reject_change("${source}" "${battery}" "${swc}" "${bad} 1")
    reject_change("${source}" "${byte}_STANDARD_REPORTING"
        "${byte}_WITH_MONITOR_DATA" "${bad} 50")
    accept_config()
endfunction()
check_owners()
reject_change("${profile}" "uint16 EventId;" "uint32 EventId;"
    "Invalid Dem adapter key types")
reject_change("${profile}" "uint16 ClassIndex;" "uint32 ClassIndex;"
    "Invalid Dem adapter key types")
reject_change("${profile}" "sint16 FailedThreshold;" "uint16 FailedThreshold;"
    "Invalid Dem counter class types")
foreach(field IN ITEMS FailedThreshold PassedThreshold)
    reject_change("${profile}" "sint16 ${field};" "sint32 ${field};"
        "Invalid Dem counter class types")
    reject_change("${profile}" "uint32 ${field}Us;" "uint64 ${field}Us;"
        "Invalid Dem time class types")
endforeach()
foreach(field IN ITEMS IncrementStepSize DecrementStepSize)
    reject_change("${profile}" "uint16 ${field};" "uint32 ${field};"
        "Invalid Dem counter class types")
endforeach()
reject_change("${profile}" "EVENT_COUNT           7u" "EVENT_COUNT 65536u"
    "Invalid Dem adapter counts")
accept_config()
reject_change("${source}" "AOSAR_DEM_COUNTER_BASED }"
    "AOSAR_DEM_MONITOR_INTERNAL }" "${bad} 1")
reject_change("${source}" "47u, 0u," "47u, 1u," "${bad} 47")
reject_change("${source}" "48u, 1u," "48u, 65535u," "${bad} 48")
reject_change("${source}" "3, -2, 1u, 1u" "3, -2, 0u, 1u" "${bad} 48")
reject_change("${source}" "1, -1," "0, -1," "${bad} 1")
reject_change("${source}" "32767u, 32768u" "32767u, 32769u" "${bad} 1")
reject_change("${source}" "1000u," "999u," "${bad} 47")
reject_change("${source}" "3600000000u" "3600000001u" "${bad} 47")
accept_config()
set(support "Invalid Dem debounce support")
reject_change("${profile}" "COUNTER_BASED_SUPPORT STD_ON"
    "COUNTER_BASED_SUPPORT STD_OFF" "${support}")
reject_change("${profile}" "TIME_BASED_SUPPORT    STD_ON"
    "TIME_BASED_SUPPORT STD_OFF" "${support}")
if(cross)
    # The Linux preprocessor evaluates ~0u at uintmax_t width.
    set(on "((~0u == 0xFFFFFFFFu) ? STD_ON : STD_OFF)")
    include("${CMAKE_CURRENT_LIST_DIR}/dem/limits.cmake")
    reject_change("${profile}" "COUNTER_BASED_SUPPORT STD_ON"
        "COUNTER_BASED_SUPPORT ${on}" "${support}")
    reject_change("${profile}" "TIME_BASED_SUPPORT    STD_ON"
        "TIME_BASED_SUPPORT ${on}" "${support}")
    accept_config()
endif()
# Disabling Retry leaves 47 in the explicit list, without a live owner.
change("${header}" "AOSAR_HOST_TX_RETRY STD_ON" "AOSAR_HOST_TX_RETRY STD_OFF")
change("${source}" "{ 47u," "{ 46u,")
reject_config("${bad} 47")
change("${header}" "#define COM_TIMEOUT_EVENT_COUNT 6u" "")
accept_config()
if(cross)
    set(opt "#define COM_TX_TIMEOUT_DEM STD_ON")
    reject_target("${header}" "${opt}"
        "${opt}\n#define COM_TIMEOUT_EVENT_COUNT 0u"
        "Inconsistent COM_TIMEOUT_EVENT_COUNT")
endif()
change("${source}" "{ 46u," "{ 47u,")
change("${header}" "AOSAR_HOST_TX_RETRY STD_OFF" "AOSAR_HOST_TX_RETRY STD_ON")
check_owners()

# The two class namespaces are independent. An enabled algorithm may
# have no array when no Com binding requires a class of that kind.
set(time "AOSAR_DEM_TIME_CLASS_COUNT      1u")
change("${profile}" "${time}" "AOSAR_DEM_TIME_CLASS_COUNT 0u")
reject_config("${bad} 65535")
change("${source}" "AOSAR_DEM_TIME_BASED }" "AOSAR_DEM_COUNTER_BASED }")
accept_config()
change("${profile}" "AOSAR_DEM_COUNTER_CLASS_COUNT   2u"
    "AOSAR_DEM_COUNTER_CLASS_COUNT 0u")
reject_config("${bad} 1")
change("${header}" "COM_RX_TIMEOUT_DEM STD_ON" "COM_RX_TIMEOUT_DEM STD_OFF")
reject_config("${bad} 49")
change("${header}" "COM_TX_TIMEOUT_DEM STD_ON" "COM_TX_TIMEOUT_DEM STD_OFF")
accept_config()
if(cross)
    # With no classes, STD_OFF is valid but both evaluations must agree.
    set(off "((~0u == 0xFFFFFFFFu) ? STD_OFF : STD_ON)")
    reject_change("${profile}" "COUNTER_BASED_SUPPORT STD_ON"
        "COUNTER_BASED_SUPPORT ${off}" "${support}")
    reject_change("${profile}" "TIME_BASED_SUPPORT    STD_ON"
        "TIME_BASED_SUPPORT ${off}" "${support}")
    accept_config()
    foreach(kind IN ITEMS COUNTER TIME)
        set(key "AOSAR_DEM_${kind}_BASED_SUPPORT")
        file(STRINGS "${profile}" line REGEX "^#define ${key} +STD_ON$")
        reject_target("${profile}" "${line}" "#define ${key} STD_OFF"
            "Inconsistent ${key}")
    endforeach()
endif()
# Explicitly empty Com list, Rx reporting enabled but no owner bound.
change("${table}" ".TimeoutEvent = DemConf_DemEventParameter_BatteryVoltage,"
    ".TimeoutEvent = 0u,")
change("${table}" ".TimeoutEvent = DemConf_DemEventParameter_FdRecord,"
    ".TimeoutEvent = 0u,")
change("${header}" "COM_RX_TIMEOUT_DEM STD_OFF"
    "COM_RX_TIMEOUT_DEM STD_ON\n#define COM_TIMEOUT_EVENT_COUNT 0u")
accept_config()
if(cross)
    reject_target("${header}" "#define COM_TIMEOUT_EVENT_COUNT 0u"
        "enum { COM_TIMEOUT_EVENT_COUNT = 0 };"
        "Inconsistent COM_TIMEOUT_EVENT_COUNT")
endif()
# Both algorithms may be disabled when their class tables are empty.
change("${profile}" "COUNTER_BASED_SUPPORT STD_ON"
    "COUNTER_BASED_SUPPORT STD_OFF")
change("${profile}" "TIME_BASED_SUPPORT    STD_ON"
    "TIME_BASED_SUPPORT STD_OFF")
accept_config()

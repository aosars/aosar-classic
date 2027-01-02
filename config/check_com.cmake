# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.25)

# Run the existing native checker once. Keep diagnostics on stderr and
# compare integer values, independent of the target's spelling or ABI.
execute_process(COMMAND "${checker}" OUTPUT_VARIABLE settings
    OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
if(settings STREQUAL "")
    message(FATAL_ERROR "Missing Com checker output")
endif()
# Equal C values do not guarantee that #ifdef selects the same layout.
set(checks "")
set(layout COM_MAIN_RX_TIME_BASE_US COM_MAIN_TX_TIME_BASE_US
    COM_TIMEOUT_EVENT_COUNT CANSM_NETWORK_HANDLE)
# Application-owned ComM tables may also be visible through CanSM_Cfg.h.
# Only native ComM exports the user count to this checker.
if(settings MATCHES "(^|\n)AOSAR_COMM_USER_COUNT=")
    list(APPEND layout AOSAR_COMM_CHANNEL_COUNT AOSAR_COMM_BUS_HANDLE
        AOSAR_COMM_NM_FULL)
endif()
if(settings MATCHES "(^|\n)AOSAR_DEM_NO_CLASS=")
    list(APPEND layout AOSAR_DEM_MONITOR_FDC_COUNT
        AOSAR_DEM_UNAVAILABLE_EVENT_COUNT AOSAR_DEM_UNAVAILABLE_DTC_COUNT)
endif()
if(settings MATCHES "(^|\n)AOSAR_DEM_NVM_ID=")
    list(APPEND layout AOSAR_DEM_NVM_STATE_VERSION AOSAR_DEM_NVM_ENTRY_COUNT
        AOSAR_DEM_NVM_FREEZE_BYTES AOSAR_DEM_NVM_PRESTORE_BASE
        AOSAR_DEM_NVM_PRESTORE_BYTES AOSAR_DEM_NVM_EXTERNAL_BASE
        AOSAR_DEM_NVM_EXTERNAL_BYTES AOSAR_DEM_NVM_FDC_BASE
        AOSAR_DEM_NVM_CYCLE_BASE AOSAR_DEM_NVM_CYCLE_STRIDE)
endif()
if(settings MATCHES "(^|\n)AOSAR_DEM_CYCLE_COUNT=")
    list(APPEND layout AOSAR_DEM_COUNTER_FDC AOSAR_DEM_TIME_FDC
        AOSAR_DEM_ONLY_CLEAR_ALL_DTCS AOSAR_DEM_DTC_SUPPRESSION
        AOSAR_DEM_EVENT_AVAILABILITY AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT
        AOSAR_DEM_DTC_SETTING_EXEMPT_MASK AOSAR_DEM_INIT_MONITOR_COUNT
        AOSAR_DEM_GENERAL_INTERFACE_SUPPORT AOSAR_DEM_GENERAL_MONITOR_CHANGE
        AOSAR_DEM_MONITOR_CHANGE_COUNT AOSAR_DEM_DTC_CHANGE_COUNT
        AOSAR_DEM_CLEAR_NOTIFY_COUNT AOSAR_DEM_CLEAR_START_COUNT
        AOSAR_DEM_CLEAR_ALLOWED_COUNT AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
        AOSAR_DEM_DATA_CHANGE_COUNT AOSAR_DEM_GENERAL_DATA_CHANGE
        AOSAR_DEM_GENERAL_UDS_CHANGE AOSAR_DEM_UDS_CHANGE_COUNT
        AOSAR_DEM_ENABLE_CONDITION_COUNT AOSAR_DEM_ENABLE_INITIAL_MASK
        AOSAR_DEM_STORAGE_CONDITION_COUNT AOSAR_DEM_STORAGE_INITIAL_MASK
        AOSAR_DEM_DTC_AGING_COUNT AOSAR_DEM_DTC_IMMEDIATE_COUNT
        AOSAR_DEM_EXTENDED_ELEMENT_COUNT AOSAR_DEM_OCCURRENCE
        AOSAR_DEM_MONITOR_DATA_COUNT AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN
        AOSAR_DEM_ASSOCIATED_ID_COUNT AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN
        AOSAR_DEM_SIGNIFICANCE AOSAR_DEM_AGING_FIRST_ACTIVE
        AOSAR_DEM_CURRENT_FDC AOSAR_DEM_FDC_MAXIMA
        AOSAR_DEM_CYCLE_COUNTERS
        AOSAR_DEM_TESTED_CYCLES
        AOSAR_DEM_SEVERITY_NO_SEVERITY AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY
        AOSAR_DEM_EXTERNAL_MONITOR_COUNT AOSAR_DEM_FREEZE_MONITOR_COUNT
        AOSAR_DEM_EXTERNAL_RECORD_COUNT AOSAR_DEM_EXTERNAL_READER_COUNT
        AOSAR_DEM_EXTERNAL_BYTES
        AOSAR_DEM_FREEZE_ELEMENT_COUNT AOSAR_DEM_FREEZE_BYTES
        AOSAR_DEM_FREEZE_MULTIPLE AOSAR_DEM_FREEZE_RECORD_COUNT
        AOSAR_DEM_PRESTORE_EVENT_COUNT AOSAR_DEM_PRESTORE_SLOTS
        AOSAR_DEM_PRESTORE_WIDTH AOSAR_DEM_PRESTORE_NVM_COUNT
        AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
        AOSAR_DEM_INDICATOR_COUNT AOSAR_DEM_INDICATOR_LINK_COUNT)
endif()
foreach(key IN LISTS layout)
    if(settings MATCHES "(^|\n)${key}=")
        set(condition "!defined(${key})")
    else()
        set(condition "defined(${key})")
    endif()
    string(APPEND checks "#if ${condition}\n#error \"Inconsistent ${key}\"\n"
        "#endif /* ${condition} */\n")
endforeach()

# Transform the rows together to avoid copying the whole assertion block
# for each additional event in a large generated table.
string(REPLACE "\n" ";" settings "${settings}")
set(event "DemConf_DemEventParameter_[A-Za-z0-9_]+")
string(CONCAT pattern "^(COM_[A-Z0-9_]+|CANIF_[A-Z0-9_]+|CANSM_[A-Z0-9_]+|"
    "AOSAR_COMM_[A-Z0-9_]+|AOSAR_DEM_[A-Z0-9_]+|${event})=([0-9]+)$")
set(invalid "${settings}")
list(FILTER invalid EXCLUDE REGEX "${pattern}")
if(NOT invalid STREQUAL "")
    message(FATAL_ERROR "Invalid Com checker output: ${invalid}")
endif()
string(CONCAT assertion "_Static_assert((\\1) == \\2UL,\n"
    "               \"Inconsistent \\1\")")
# The three aging policies are Boolean expressions in generated C.
string(CONCAT policy "_Static_assert(((\\1) ? 1u : 0u) == \\2u,\n"
    "               \"Inconsistent \\1\")")
list(TRANSFORM settings REPLACE "^(AOSAR_DEM_AGING_[A-Z_]+)=([01])$"
    "${policy}")
list(TRANSFORM settings REPLACE "${pattern}" "${assertion}")
list(JOIN settings ";\n" values)
file(CONFIGURE OUTPUT Aosar_CheckedCom.h CONTENT
"/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_CheckedCom.h
 * @brief Com settings used by the native ECU checker.
 */
#ifndef AOSAR_CHECKED_COM_H
#define AOSAR_CHECKED_COM_H

@checks@
@values@;
#endif /* AOSAR_CHECKED_COM_H */
" @ONLY NEWLINE_STYLE LF)

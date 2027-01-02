/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file Dem_StatusConfig.h
 * @brief Validate the operation cycle graph and optional DTC bindings.
 */

#ifndef DEM_STATUSCONFIG_H
#define DEM_STATUSCONFIG_H

#include "Aosar_DemCycle_Cfg.h"
#include "Dem_Cfg.h"
#include "Std_Types.h"
#ifdef AOSAR_NATIVE_DEM_DTC
#include "Aosar_DemDtc_Cfg.h"
#elif defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
#error "Dem extended elements require DTC mapping"
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef AOSAR_NATIVE_DEM_NVM
#include "Aosar_DemNvM_Cfg.h"
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_DTC_SUPPRESSION
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem suppression requires DTC mapping"
#endif
_Static_assert((AOSAR_DEM_DTC_SUPPRESSION) == STD_ON,
               "Invalid Dem suppression switch");
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */

#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem setting exemptions require DTC mapping"
#elif (AOSAR_DEM_DTC_MEMORY_COUNT) <= 31u
/* ECUC_Dem_00993 applies only to user memories. Check before narrowing. */
_Static_assert(((AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) != 0u) &&
                   (((AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) & 1u) == 0u) &&
                   ((uint64)(AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) <
                    (1UL << (AOSAR_DEM_DTC_MEMORY_COUNT))),
               "Invalid Dem setting exemptions");
#endif /* DTC memory count within the supported range */
#endif /* defined(AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) */

#ifdef AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem unmapped event clearing requires DTC mapping"
#endif /* !defined(AOSAR_NATIVE_DEM_DTC) */
_Static_assert((AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) == STD_ON,
               "Invalid Dem unmapped event clear switch");
#endif /* defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) */

#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem clear limitation requires DTC mapping"
#endif
_Static_assert((AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) == STD_ON,
               "Invalid Dem clear limitation");
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */

#if defined(AOSAR_DEM_MONITOR_DATA_COUNT) != \
    defined(AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN)
#error "Incomplete Dem monitor data configuration"
#elif defined(AOSAR_DEM_MONITOR_DATA_COUNT)
#if !defined(AOSAR_NATIVE_DEM_DTC) || \
    (!defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) && \
     !defined(AOSAR_DEM_FREEZE_MONITOR_COUNT))
#error "Dem monitor data require a DTC data consumer"
#endif /* No monitor data consumer */
_Static_assert(((AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN) == STD_ON) ||
                   ((AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN) == STD_OFF),
               "Invalid Dem monitor data byte order");
#ifdef AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN
_Static_assert((AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN) ==
                   (AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN),
               "Inconsistent Dem internal byte order");
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN) */
#endif /* Monitor data configuration */

#if defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) != \
    defined(AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN)
#error "Incomplete Dem associated ID configuration"
#elif defined(AOSAR_DEM_ASSOCIATED_ID_COUNT)
#if !defined(AOSAR_NATIVE_DEM_DTC) || !defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
#error "Dem associated IDs require DTC extended elements"
#else
_Static_assert(((AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN) == STD_ON) ||
                   ((AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN) == STD_OFF),
               "Invalid Dem associated ID byte order");
#endif /* DTC extended elements */
#endif /* Associated ID configuration */

#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
#if !defined(AOSAR_NATIVE_DEM_DTC) || !defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
#error "Dem first active aging requires DTC extended elements"
#endif /* No DTC extended elements */
_Static_assert((AOSAR_DEM_AGING_FIRST_ACTIVE) == STD_ON,
               "Invalid Dem first active aging switch");
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */

#ifdef AOSAR_DEM_SIGNIFICANCE
#if !defined(AOSAR_NATIVE_DEM_DTC) || !defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
#error "Dem significance requires DTC extended elements"
#endif /* No DTC extended elements */
_Static_assert((AOSAR_DEM_SIGNIFICANCE) == STD_ON,
               "Invalid Dem significance switch");
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */

#ifdef AOSAR_DEM_CURRENT_FDC
#ifndef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
#error "Dem current FDC requires extended elements"
#endif /* No extended elements */
_Static_assert((AOSAR_DEM_CURRENT_FDC) == STD_ON,
               "Invalid Dem current FDC switch");
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */

#if defined(AOSAR_DEM_NVM_FDC_BASE) && !defined(AOSAR_DEM_FDC_MAXIMA)
#error "Nonvolatile Dem FDC peaks require peak elements"
#endif /* FDC storage prerequisites */

#ifdef AOSAR_DEM_FDC_MAXIMA
#ifndef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
#error "Dem FDC maxima require extended elements"
#endif /* No extended elements */
_Static_assert((AOSAR_DEM_FDC_MAXIMA) == STD_ON,
               "Invalid Dem FDC maxima switch");
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */

#ifdef AOSAR_DEM_NVM_CYCLE_BASE
#ifndef AOSAR_DEM_CYCLE_COUNTERS
#error "Nonvolatile Dem cycle counters require cycle elements"
#endif /* !defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_TESTED_CYCLES
_Static_assert((AOSAR_DEM_NVM_CYCLE_STRIDE) == 5u,
               "Invalid Dem tested counter stride");
#else
_Static_assert((AOSAR_DEM_NVM_CYCLE_STRIDE) == 3u,
               "Invalid Dem cycle counter stride");
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

#ifdef AOSAR_DEM_CYCLE_COUNTERS
#ifndef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
#error "Dem cycle counters require extended elements"
#endif /* No extended elements */
_Static_assert((AOSAR_DEM_CYCLE_COUNTERS) == STD_ON,
               "Invalid Dem cycle counter switch");
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_TESTED_CYCLES
#ifndef AOSAR_DEM_CYCLE_COUNTERS
#error "Dem tested cycles require cycle counters"
#endif /* No cycle counters */
_Static_assert((AOSAR_DEM_TESTED_CYCLES) == STD_ON,
               "Invalid Dem tested cycle switch");
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */

/* Fixed configuration arrays only. Neither sizeof evaluates its operand. */
#define DEM_TABLE_LENGTH(table) (sizeof(table) / sizeof((table)[0]))

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
#if defined(AOSAR_NATIVE_DEM_NVM) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#error "Runtime event availability requires volatile status or ordered entries"
#elif defined(AOSAR_NATIVE_DEM_NVM) && \
    defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT)
#error "Ordered Dem availability requires initially available events"
#endif /* Storage with runtime availability */
_Static_assert((AOSAR_DEM_EVENT_AVAILABILITY) == STD_ON,
               "Invalid Dem availability switch");
#ifdef AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT
_Static_assert(((AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) <=
                    (AOSAR_DEM_EVENT_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemInitialUnavailableIndices) ==
                    (AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT)),
               "Invalid Dem initial availability count");
#endif /* defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) */
#elif defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT)
#error "Initial event exclusions require runtime availability"
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

#if defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_READER_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_BYTES)
#if !defined(AOSAR_NATIVE_DEM_DTC) || \
    !defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) || \
    !defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) || \
    !defined(AOSAR_DEM_EXTERNAL_READER_COUNT) || \
    !defined(AOSAR_DEM_EXTERNAL_BYTES)
#error "Incomplete Dem external record configuration"
#endif /* Required external record tables */
#endif /* External records */

#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
#if !defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) || \
    !defined(AOSAR_DEM_MONITOR_DATA_COUNT)
#error "Dem monitor readers require external records and monitor data"
#else
_Static_assert(((AOSAR_DEM_EXTERNAL_MONITOR_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) <=
                    (AOSAR_DEM_EXTERNAL_READER_COUNT)),
               "Invalid Dem monitor reader count");
#define DEM_PLAIN_READERS \
    ((AOSAR_DEM_EXTERNAL_READER_COUNT) - (AOSAR_DEM_EXTERNAL_MONITOR_COUNT))

static inline boolean Dem_UsesMonitor(uint32 reader)
{
#if (DEM_PLAIN_READERS) > 0u
    return reader >= DEM_PLAIN_READERS;
#else
    (void)reader;
    return TRUE;
#endif /* Mixed or monitor-only readers */
}
#endif /* Reader prerequisites */
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */

#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
#if !defined(AOSAR_NATIVE_DEM_NVM) || !defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
#error "Nonvolatile Dem external data requires record tables and NvM"
#else
_Static_assert(DEM_EXTERNAL_BYTES ==
                   ((uint64)(AOSAR_DEM_EXTERNAL_RECORD_COUNT) +
                    (AOSAR_DEM_DTC_COUNT) + (AOSAR_DEM_EXTERNAL_BYTES)),
               "Invalid Dem external storage size");
#endif /* Ordered external records */
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) != defined(AOSAR_DEM_FREEZE_BYTES)
#error "Dem freeze frames require both element and byte counts"
#elif defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) && !defined(AOSAR_NATIVE_DEM_DTC)
#error "Dem freeze frames require DTC mapping"
#endif /* Freeze frame prerequisites */

#if defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) || \
    defined(AOSAR_DEM_PRESTORE_SLOTS) || defined(AOSAR_DEM_PRESTORE_WIDTH)
#if !defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    !defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) || \
    !defined(AOSAR_DEM_PRESTORE_SLOTS) || !defined(AOSAR_DEM_PRESTORE_WIDTH)
#error "Incomplete Dem prestorage configuration"
#else
_Static_assert(((AOSAR_DEM_PRESTORE_SLOTS) > 0u) &&
                   ((AOSAR_DEM_PRESTORE_SLOTS) <= 255u) &&
                   ((AOSAR_DEM_PRESTORE_EVENT_COUNT) > 0u) &&
                   ((AOSAR_DEM_PRESTORE_EVENT_COUNT) <=
                    (AOSAR_DEM_EVENT_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemPrestoreEvents) ==
                    (AOSAR_DEM_PRESTORE_EVENT_COUNT)) &&
                   ((AOSAR_DEM_PRESTORE_WIDTH) > 0u) &&
                   ((AOSAR_DEM_PRESTORE_WIDTH) <= (AOSAR_DEM_FREEZE_BYTES)),
               "Invalid Dem prestorage dimensions");
#endif /* Complete prestorage configuration */
#endif /* Optional prestorage */

/* ECUC_Dem_00948. The persistent list is a subset of the RAM list. */
#if defined(AOSAR_DEM_PRESTORE_NVM_COUNT) != \
    defined(AOSAR_DEM_NVM_PRESTORE_BYTES)
#error "Incomplete Dem nonvolatile prestorage"
#elif defined(AOSAR_DEM_PRESTORE_NVM_COUNT)
#if !defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) || !defined(AOSAR_NATIVE_DEM_NVM)
#error "Nonvolatile Dem prestorage requires RAM prestorage and NvM"
#else
_Static_assert(((AOSAR_DEM_PRESTORE_NVM_COUNT) > 0u) &&
                   ((AOSAR_DEM_PRESTORE_NVM_COUNT) <=
                    (AOSAR_DEM_PRESTORE_EVENT_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemPrestoreNvMEvents) ==
                    (AOSAR_DEM_PRESTORE_NVM_COUNT)),
               "Invalid Dem nonvolatile prestorage count");
#endif /* RAM and NvM prerequisites */
#endif /* Optional persistent candidates */

#ifdef AOSAR_DEM_FREEZE_MULTIPLE
#ifndef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#error "Multiple Dem records require a freeze frame table"
#else
_Static_assert(((AOSAR_DEM_FREEZE_MULTIPLE) == STD_ON) &&
                   (DEM_TABLE_LENGTH(Aosar_DemFreezeLimits) ==
                    (AOSAR_DEM_DTC_COUNT)),
               "Invalid Dem freeze frame limits");
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */

#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
#ifndef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#error "Configured Dem records require a freeze frame table"
#else
_Static_assert(((AOSAR_DEM_FREEZE_RECORD_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_FREEZE_RECORD_COUNT) <=
                    (254u * (AOSAR_DEM_DTC_MEMORY_COUNT))) &&
                   (DEM_TABLE_LENGTH(Aosar_DemFreezeRecords) ==
                    (AOSAR_DEM_FREEZE_RECORD_COUNT)),
               "Invalid Dem freeze frame record count");
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#define DEM_FRAME_FLAGS (AOSAR_DEM_FREEZE_RECORD_COUNT)
/* Values in the generated record table, independent of the storage enum. */
#define DEM_FRAME_THRESHOLD 0x10u
#define DEM_FRAME_EVERY     0x20u
#ifndef AOSAR_DEM_NVM_FREEZE_BYTES
#define DEM_FRAME_FDC
#elif DEM_ORDERED_BASE == 17u
#define DEM_FRAME_FDC
#endif /* RAM records or DMC v17/v18 */
#else
#define DEM_FRAME_FLAGS 0u
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */

#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
#if !defined(AOSAR_NATIVE_DEM_NVM) || !defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT)
#error "Stored Dem freeze frames require storage and a freeze frame table"
#else
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
_Static_assert((DEM_ORDERED_BASE == 15u) || (DEM_ORDERED_BASE == 17u),
               "Invalid Dem configured-record version");
#elif defined(AOSAR_DEM_FREEZE_MULTIPLE)
_Static_assert(DEM_ORDERED_BASE == 13u, "Invalid Dem multi-record version");
#else
_Static_assert(DEM_ORDERED_BASE == 11u, "Invalid Dem single-record version");
#endif /* Persistent record format */
#ifdef DEM_FRAME_FDC
#define DEM_FRAME_CYCLES (AOSAR_DEM_DTC_COUNT)
#else
#define DEM_FRAME_CYCLES 0u
#endif /* defined(DEM_FRAME_FDC) */
_Static_assert((AOSAR_DEM_NVM_FREEZE_BYTES) ==
                   ((uint32)(AOSAR_DEM_DTC_COUNT) + DEM_FRAME_FLAGS +
                    DEM_FRAME_CYCLES + (AOSAR_DEM_FREEZE_BYTES)),
               "Invalid Dem freeze frame storage");
#endif /* Storage and freeze frame table */
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

#ifdef AOSAR_DEM_OCCURRENCE
#if !defined(AOSAR_NATIVE_DEM_DTC) || !defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
#error "Dem occurrence counting requires extended elements"
#elif defined(AOSAR_NATIVE_DEM_NVM) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#error "Stored Dem occurrences require ordered entries"
#else
_Static_assert(((AOSAR_DEM_OCCURRENCE) == STD_ON) &&
                   ((uint32)AOSAR_DEM_PROCESS_OCCCTR_CDTC == 0u) &&
                   ((uint32)AOSAR_DEM_PROCESS_OCCCTR_TF == 1u),
               "Invalid Dem occurrence encoding");
#endif /* Occurrence prerequisites */
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
#if !defined(AOSAR_DEM_OCCURRENCE) || !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#error "Early Dem occurrence limits require persisted occurrences"
#endif /* Ordered occurrence counters */
#define DEM_LIMIT_ROWS (AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT)
_Static_assert((DEM_LIMIT_ROWS > 0u) &&
                   ((uint64)DEM_LIMIT_ROWS <= (AOSAR_DEM_EVENT_DTC_COUNT)),
               "Invalid Dem occurrence limit count");
#elif defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#define DEM_LIMIT_ROWS 0u
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */

_Static_assert(
    ((AOSAR_DEM_CYCLE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_CYCLE_COUNT) <= 256u) &&
        (DEM_TABLE_LENGTH(Aosar_DemCycles) == (AOSAR_DEM_CYCLE_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemEventCycles) == (AOSAR_DEM_EVENT_COUNT)),
    "Invalid Dem cycle count");

#ifdef AOSAR_NATIVE_DEM_DTC
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF
_Static_assert((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF,
               "Inconsistent Dem combination switch");
#else
_Static_assert((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON,
               "Inconsistent Dem combination switch");
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF */
_Static_assert(((uint32)AOSAR_DEM_DISPLACEMENT_NONE == 0u) &&
                   ((uint32)AOSAR_DEM_DISPLACEMENT_FULL == 1u) &&
                   ((uint32)AOSAR_DEM_DISPLACEMENT_PRIO_OCC == 2u),
               "Invalid Dem displacement encoding");
_Static_assert(
    ((AOSAR_DEM_CYCLE_HAS_DTCS) == STD_ON) &&
        ((AOSAR_DEM_DTC_TRANSLATION) == 1u) &&
        ((AOSAR_DEM_DTC_MEMORY_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_DTC_MEMORY_COUNT) <= 31u) &&
        ((AOSAR_DEM_DTC_ATTRIBUTE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_DTC_ATTRIBUTE_COUNT) <= 65535u) &&
        ((AOSAR_DEM_DTC_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_DTC_COUNT) <= 65535u) &&
        ((AOSAR_DEM_EVENT_DTC_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_EVENT_DTC_COUNT) <= (AOSAR_DEM_EVENT_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemMemories) == (AOSAR_DEM_DTC_MEMORY_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemDtcAttributes) ==
         (AOSAR_DEM_DTC_ATTRIBUTE_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemDtcs) == (AOSAR_DEM_DTC_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemEventDtcs) == (AOSAR_DEM_EVENT_DTC_COUNT)),
    "Invalid Dem DTC layout");
#else
_Static_assert((AOSAR_DEM_CYCLE_HAS_DTCS) == STD_OFF, "Missing Dem DTC table");
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#if defined(AOSAR_DEM_MIL_INDEX) || defined(AOSAR_DEM_PERMANENT_COUNT)
#error "Native Dem status does not own OBD state"
#endif /* AOSAR_DEM_MIL_INDEX or AOSAR_DEM_PERMANENT_COUNT */

#ifdef AOSAR_DEM_INDICATOR_COUNT
_Static_assert(((AOSAR_DEM_INDICATOR_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_INDICATOR_COUNT) <= 255u) &&
                   (DEM_TABLE_LENGTH(Aosar_DemIndicatorIds) ==
                    (AOSAR_DEM_INDICATOR_COUNT)),
               "Invalid Dem indicator count");
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
_Static_assert(((uint32)AOSAR_DEM_INDICATOR_OFF == 0u) &&
                   ((uint32)AOSAR_DEM_INDICATOR_CONTINUOUS == 1u) &&
                   ((uint32)AOSAR_DEM_INDICATOR_SLOW_FLASH == 2u) &&
                   ((uint32)AOSAR_DEM_INDICATOR_FAST_FLASH == 3u) &&
                   ((uint32)AOSAR_DEM_INDICATOR_BLINKING == 4u) &&
                   ((uint32)AOSAR_DEM_INDICATOR_BLINK_CONT == 5u),
               "Invalid Dem indicator priorities");
_Static_assert(((AOSAR_DEM_INDICATOR_LINK_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_INDICATOR_LINK_COUNT) <=
                    ((uint64)(AOSAR_DEM_EVENT_COUNT) *
                     (AOSAR_DEM_INDICATOR_COUNT))) &&
                   (DEM_TABLE_LENGTH(Aosar_DemIndicatorBindings) ==
                    (AOSAR_DEM_INDICATOR_LINK_COUNT)),
               "Invalid Dem indicator bindings");
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
_Static_assert(
    ((AOSAR_DEM_DTC_AGING_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_DTC_AGING_COUNT) <= (AOSAR_DEM_EVENT_DTC_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemAgingDtcs) == (AOSAR_DEM_DTC_AGING_COUNT)) &&
        ((uint64)(AOSAR_DEM_AGING_TESTED) <= 1u) &&
        ((uint64)(AOSAR_DEM_AGING_NOT_FAILED) <= 1u) &&
        ((uint64)(AOSAR_DEM_AGING_CLEAR_TFSLC) <= 1u),
    "Invalid Dem aging policy");
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

#if !defined(AOSAR_NATIVE_DEM_NVM) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#error "Ordered Dem entries require an NvM block"
#endif /* Ordered entries without AOSAR_NATIVE_DEM_NVM */
#if !defined(AOSAR_NATIVE_DEM_NVM) && defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT)
#error "Immediate Dem storage requires a configured NvM block"
#endif /* Immediate DTCs without AOSAR_NATIVE_DEM_NVM */
#ifdef AOSAR_DEM_DTC_IMMEDIATE_COUNT
#define DEM_HAS_IMMEDIATE
_Static_assert(((AOSAR_DEM_DTC_IMMEDIATE_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_DTC_IMMEDIATE_COUNT) <=
                    (AOSAR_DEM_EVENT_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemImmediateDtcs) ==
                    (AOSAR_DEM_DTC_IMMEDIATE_COUNT)),
               "Invalid immediate Dem storage");
#endif /* defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) */

#ifdef AOSAR_NATIVE_DEM_NVM
/* Only aging adds the pending-after-removal byte to each event. The
 * highest enabled extension determines the version, including when
 * lower optional sections are absent. */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
#define DEM_EVENT_BYTES 6u
#define DEM_AGING_ROWS  (AOSAR_DEM_DTC_AGING_COUNT)
_Static_assert((AOSAR_DEM_NVM_AGING_COUNT) == DEM_AGING_ROWS,
               "Invalid Dem aging storage");
#else
#define DEM_EVENT_BYTES 5u
#define DEM_AGING_ROWS  0u
#ifdef AOSAR_DEM_NVM_AGING_COUNT
#error "Missing Dem aging policy"
#endif /* defined(AOSAR_DEM_NVM_AGING_COUNT) */
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
/* Ordered storage records first admission through the resident key. */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#define DEM_FIRST_ROWS (AOSAR_DEM_DTC_IMMEDIATE_COUNT)
_Static_assert((AOSAR_DEM_NVM_IMMEDIATE_COUNT) == DEM_FIRST_ROWS,
               "Invalid immediate Dem storage");
#else
#define DEM_FIRST_ROWS 0u
/* Dem_Config.h rejects separate admission flags for all block clients. */
#if defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT) && \
    !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
#error "Missing immediate Dem storage"
#endif /* Unmatched flags in earlier layouts */
#endif /* First-occurrence flags in DMC v3 through v5 */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
#define DEM_LAMP_ROWS (AOSAR_DEM_INDICATOR_LINK_COUNT)
_Static_assert((AOSAR_DEM_NVM_INDICATOR_COUNT) == DEM_LAMP_ROWS,
               "Invalid Dem indicator storage");
#else
#define DEM_LAMP_ROWS 0u
#ifdef AOSAR_DEM_NVM_INDICATOR_COUNT
#error "Missing Dem indicator bindings"
#endif /* defined(AOSAR_DEM_NVM_INDICATOR_COUNT) */
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Ordered Dem entries require mapped DTCs"
#endif /* !defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef AOSAR_DEM_OCCURRENCE
#define DEM_STATE_VERSION (DEM_ORDERED_BASE + 1u)
#define DEM_ENTRY_STRIDE  3u
#else
#define DEM_STATE_VERSION DEM_ORDERED_BASE
#define DEM_ENTRY_STRIDE  2u
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#define DEM_ENTRY_BYTES \
    ((2u * (AOSAR_DEM_DTC_MEMORY_COUNT)) + \
     (DEM_ENTRY_STRIDE * (AOSAR_DEM_NVM_ENTRY_COUNT)))
#elif defined(AOSAR_DEM_INDICATOR_LINK_COUNT)
#define DEM_STATE_VERSION 5u
#elif defined(AOSAR_DEM_DTC_AGING_COUNT)
#define DEM_STATE_VERSION 4u
#elif defined(DEM_HAS_IMMEDIATE)
#define DEM_STATE_VERSION 3u
#else
#define DEM_STATE_VERSION 2u
#endif /* AOSAR_DEM_NVM_ENTRY_COUNT or earlier DMC layout */
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#define DEM_ENTRY_BYTES 0u
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
_Static_assert(((AOSAR_DEM_CYCLE_NVM_CONFIG) == (AOSAR_DEM_NVM_CONFIG)) &&
                   ((AOSAR_DEM_NVM_CYCLES) == (AOSAR_DEM_CYCLE_COUNT)) &&
                   (DEM_PREFIX_VERSION == DEM_STATE_VERSION),
               "Invalid Dem cycle storage");
_Static_assert((AOSAR_DEM_NVM_RECORD) ==
                   (18UL + (4UL * (AOSAR_DEM_NVM_COUNT)) +
                    (2UL * (AOSAR_DEM_CYCLE_COUNT)) +
                    ((uint32)DEM_EVENT_BYTES * (AOSAR_DEM_EVENT_COUNT)) +
                    DEM_FIRST_ROWS + (2UL * DEM_AGING_ROWS) +
                    (2UL * DEM_LAMP_ROWS) + DEM_ENTRY_BYTES + DEM_FRAME_BYTES +
                    DEM_PRESTORE_BYTES + DEM_EXTERNAL_BYTES + DEM_FDC_BYTES +
                    DEM_COUNT_BYTES),
               "Invalid Dem status storage");
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_INDICATOR_COUNT
/* IDs may be sparse. Pairs are sorted by event, then by lamp. */
static inline boolean Dem_ValidIndicators(void)
{
    for (uint32 i = 1u; i < (AOSAR_DEM_INDICATOR_COUNT); ++i) {
        if (Aosar_DemIndicatorIds[i] <= Aosar_DemIndicatorIds[i - 1u]) {
            return FALSE;
        }
    }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_INDICATOR_LINK_COUNT); ++i) {
        const Aosar_DemIndicatorBindingType *row =
            &Aosar_DemIndicatorBindings[i];
        const uint32 key =
            ((uint32)row->EventIndex * 256u) + row->IndicatorIndex;
        if ((row->EventIndex >= (AOSAR_DEM_EVENT_COUNT)) ||
            (row->IndicatorIndex >= (AOSAR_DEM_INDICATOR_COUNT)) ||
            ((i > 0u) && (key <= previous)) || (row->FailureThreshold == 0u) ||
            (row->Behaviour < AOSAR_DEM_INDICATOR_CONTINUOUS) ||
            (row->Behaviour > AOSAR_DEM_INDICATOR_BLINK_CONT)) {
            return FALSE;
        }
        previous = key;
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    return TRUE;
}
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */

#if defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) != \
    defined(AOSAR_DEM_ENABLE_INITIAL_MASK)
#error "Incomplete Dem enable conditions"
#elif defined(AOSAR_DEM_ENABLE_CONDITION_COUNT)
#if ((AOSAR_DEM_ENABLE_CONDITION_COUNT) < 1u) || \
    ((AOSAR_DEM_ENABLE_CONDITION_COUNT) > 32u)
#error "Invalid Dem enable condition count"
#else
/* Widen before shifting so the last valid condition can use bit 31. */
_Static_assert(
    ((uint64)(AOSAR_DEM_ENABLE_INITIAL_MASK) <
     ((uint64)1u << (AOSAR_DEM_ENABLE_CONDITION_COUNT))) &&
        (DEM_TABLE_LENGTH(Aosar_DemEnableMasks) == (AOSAR_DEM_EVENT_COUNT)),
    "Invalid Dem enable masks");
#endif /* Condition count in range */
#endif /* Optional enable conditions */

#if defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) != \
    defined(AOSAR_DEM_STORAGE_INITIAL_MASK)
#error "Incomplete Dem storage conditions"
#elif defined(AOSAR_DEM_STORAGE_CONDITION_COUNT)
#if ((AOSAR_DEM_STORAGE_CONDITION_COUNT) < 1u) || \
    ((AOSAR_DEM_STORAGE_CONDITION_COUNT) > 32u)
#error "Invalid Dem storage condition count"
#elif defined(AOSAR_NATIVE_DEM_NVM) || defined(AOSAR_DEM_DTC_AGING_COUNT) || \
    defined(AOSAR_DEM_FREEZE_RECORD_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) || \
    defined(AOSAR_DEM_CYCLE_COUNTERS) || defined(AOSAR_DEM_OCCURRENCE)
#error "Unsupported Dem storage condition profile"
#else
_Static_assert(
    ((uint64)(AOSAR_DEM_STORAGE_INITIAL_MASK) <
     ((uint64)1u << (AOSAR_DEM_STORAGE_CONDITION_COUNT))) &&
        (DEM_TABLE_LENGTH(Aosar_DemStorageMasks) == (AOSAR_DEM_EVENT_COUNT)),
    "Invalid Dem storage masks");
#endif /* Supported count and storage profile */
#endif /* Optional storage conditions */

#ifdef AOSAR_DEM_GENERAL_INTERFACE_SUPPORT
_Static_assert((AOSAR_DEM_GENERAL_INTERFACE_SUPPORT) == STD_ON,
               "Invalid Dem general interface support");
#endif /* defined(AOSAR_DEM_GENERAL_INTERFACE_SUPPORT) */
#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
#ifndef AOSAR_DEM_GENERAL_INTERFACE_SUPPORT
#error "Dem general monitor notification requires general interface support"
#endif /* !defined(AOSAR_DEM_GENERAL_INTERFACE_SUPPORT) */
_Static_assert((AOSAR_DEM_GENERAL_MONITOR_CHANGE) == STD_ON,
               "Invalid Dem general monitor notification");
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */

#if defined(AOSAR_DEM_GENERAL_UDS_CHANGE) || defined(AOSAR_DEM_UDS_CHANGE_COUNT)
#define DEM_UDS_NOTIFY
#endif /* General or event-specific UDS notification */
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
#ifndef AOSAR_DEM_GENERAL_INTERFACE_SUPPORT
#error "Dem general data notification requires general interface support"
#elif !defined(AOSAR_DEM_DATA_CHANGE_COUNT)
#error "Dem general data notification requires event bindings"
#endif /* General interface and paired events */
_Static_assert((AOSAR_DEM_GENERAL_DATA_CHANGE) == STD_ON,
               "Invalid Dem general data notification");
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem data notifications require DTC mapping"
#elif !defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) && \
    !defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
#error "Dem data notifications require stored records"
#else
_Static_assert(
    ((AOSAR_DEM_DATA_CHANGE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_DATA_CHANGE_COUNT) <=
         (AOSAR_DEM_EVENT_DTC_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemDataChangeIndices) ==
         (AOSAR_DEM_DATA_CHANGE_COUNT)),
    "Invalid Dem data change count");
#endif /* Stored records */
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem clear permissions require DTC mapping"
#else
_Static_assert(
    ((AOSAR_DEM_CLEAR_ALLOWED_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_CLEAR_ALLOWED_COUNT) <=
         (AOSAR_DEM_EVENT_DTC_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemClearAllowedIndices) ==
         (AOSAR_DEM_CLEAR_ALLOWED_COUNT)),
    "Invalid Dem clear permission count");
#endif /* !defined(AOSAR_NATIVE_DEM_DTC) */
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

#if defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    defined(AOSAR_DEM_CLEAR_START_COUNT)
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem clear notifications require DTC mapping"
#elif !defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    !defined(AOSAR_DEM_CLEAR_START_COUNT)
#error "Incomplete Dem clear notifications"
#else
/* ECUC_Dem_00925, 00927. START listeners precede FINISH listeners. */
_Static_assert(((AOSAR_DEM_CLEAR_NOTIFY_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_CLEAR_NOTIFY_COUNT) <= 255u) &&
                   ((uint64)(AOSAR_DEM_CLEAR_START_COUNT) <=
                    (uint64)(AOSAR_DEM_CLEAR_NOTIFY_COUNT)),
               "Invalid Dem clear notification counts");
#endif /* Complete binding */
#endif /* Clear notifications */

#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
#ifndef AOSAR_NATIVE_DEM_DTC
#error "Dem DTC notifications require DTC mapping"
#endif /* !defined(AOSAR_NATIVE_DEM_DTC) */
_Static_assert(((AOSAR_DEM_DTC_CHANGE_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_DTC_CHANGE_COUNT) <= 65535u),
               "Invalid Dem DTC change count");
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
#if defined(DEM_UDS_NOTIFY) || defined(AOSAR_DEM_DTC_CHANGE_COUNT)
#define DEM_STATUS_NOTIFY
#endif /* Event or primary DTC changes */

#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
_Static_assert((AOSAR_DEM_GENERAL_UDS_CHANGE) == STD_ON,
               "Invalid Dem general UDS notification");
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
_Static_assert(
    ((AOSAR_DEM_UDS_CHANGE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_UDS_CHANGE_COUNT) <= 65535u) &&
        (DEM_TABLE_LENGTH(Aosar_DemUdsChangeIndices) ==
         (AOSAR_DEM_UDS_CHANGE_COUNT)),
    "Invalid Dem UDS change count");
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */

#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
_Static_assert(
    ((AOSAR_DEM_MONITOR_CHANGE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_MONITOR_CHANGE_COUNT) <= 65535u) &&
        (DEM_TABLE_LENGTH(Aosar_DemMonitorChangeIndices) ==
         (AOSAR_DEM_MONITOR_CHANGE_COUNT)),
    "Invalid Dem monitor change count");
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
_Static_assert(
    ((AOSAR_DEM_INIT_MONITOR_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_INIT_MONITOR_COUNT) <= (AOSAR_DEM_EVENT_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemInitMonitorIndices) ==
         (AOSAR_DEM_INIT_MONITOR_COUNT)),
    "Invalid Dem monitor initialization count");
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

#if defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) || \
    defined(AOSAR_DEM_UDS_CHANGE_COUNT)
/* ECUC_Dem_00936 and 00628 permit several callbacks for one event. */
static inline boolean Dem_ValidChangeIndices(const uint16 *indices,
                                             uint32 count)
{
    for (uint32 i = 0u; i < count; ++i) {
        if ((indices[i] >= (AOSAR_DEM_EVENT_COUNT)) ||
            ((i > 0u) && (indices[i] < indices[i - 1u]))) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* Event-specific change callbacks */

/* Use a widened bound so cycle 255 remains valid with 256 cycles. */
static inline boolean Dem_ValidCycles(void)
{
#ifdef AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT); ++i) {
        const uint32 index = Aosar_DemInitialUnavailableIndices[i];
        if ((index >= (AOSAR_DEM_EVENT_COUNT)) ||
            ((i > 0u) && (index <= Aosar_DemInitialUnavailableIndices[i - 1u]))) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) */
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
    if (!Dem_ValidChangeIndices(Aosar_DemMonitorChangeIndices,
                                AOSAR_DEM_MONITOR_CHANGE_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
    if (!Dem_ValidChangeIndices(Aosar_DemUdsChangeIndices,
                                AOSAR_DEM_UDS_CHANGE_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_COUNT
    if (!Dem_ValidIndicators()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
        const uint32 index = Aosar_DemInitMonitorIndices[i];
        if ((index >= (AOSAR_DEM_EVENT_COUNT)) ||
            ((i > 0u) && (index <= Aosar_DemInitMonitorIndices[i - 1u]))) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    const uint32 count = AOSAR_DEM_CYCLE_COUNT;
#ifdef AOSAR_NATIVE_DEM_NVM
    if (Aosar_DemCycleLayoutId != (AOSAR_DEM_NVM_CONFIG)) {
        return FALSE;
    }
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    for (uint32 i = 0u; i < count; ++i) {
        if (((i > 0u) &&
             (Aosar_DemCycles[i].Id <= Aosar_DemCycles[i - 1u].Id)) ||
            (!Aosar_DemCycles[i].Dependent &&
             (Aosar_DemCycles[i].LeadingIndex != 0u))) {
            return FALSE;
        }
        uint32 node = i;
        uint32 depth = 0u;
        while (Aosar_DemCycles[node].Dependent) {
            node = Aosar_DemCycles[node].LeadingIndex;
            ++depth;
            if ((node >= count) || (depth >= count)) {
                return FALSE;
            }
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const Aosar_DemEventCycleType *rule = &Aosar_DemEventCycles[i];
#if defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) && \
    ((AOSAR_DEM_ENABLE_CONDITION_COUNT) < 32u)
        if (Aosar_DemEnableMasks[i] >=
            ((uint32)1u << (AOSAR_DEM_ENABLE_CONDITION_COUNT))) {
            return FALSE;
        }
#endif /* Not all mask bits are valid */
#if defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) && \
    ((AOSAR_DEM_STORAGE_CONDITION_COUNT) < 32u)
        if (Aosar_DemStorageMasks[i] >=
            ((uint32)1u << (AOSAR_DEM_STORAGE_CONDITION_COUNT))) {
            return FALSE;
        }
#endif /* Not all storage bits are valid */
        if ((rule->EventId != Aosar_DemEvents[i].EventId) ||
            (rule->CycleIndex >= count) ||
            (rule->ConfirmationThreshold == 0u)) {
            return FALSE;
        }
    }
    return TRUE;
}

#ifdef AOSAR_NATIVE_DEM_DTC
/* SWS_Dem_01190 limits this event API to 0xEF in either origin. */
#define DEM_EXTENDED_LAST      0xefu
#define DEM_EXTENDED_USER_LAST 0xfeu
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
/* One selector per element, independent of its encoded width. */
/* Only the opted-in elements displace high reader indices. */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
#define DEM_EXT_SINCE_LAST  251u
#define DEM_EXT_SINCE_FIRST 252u
#define DEM_EXT_FAILED      253u
#ifdef AOSAR_DEM_TESTED_CYCLES
#define DEM_EXT_TESTED_LAST  249u
#define DEM_EXT_TESTED_FIRST 250u
#define DEM_EXT_CYCLE_START  DEM_EXT_TESTED_LAST
#else
#define DEM_EXT_CYCLE_START DEM_EXT_SINCE_LAST
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */

static inline boolean Dem_CycleElement(uint32 kind)
{
    return (kind >= DEM_EXT_CYCLE_START) && (kind <= DEM_EXT_FAILED);
}
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_FDC_MAXIMA
#define DEM_EXT_CYCLE_MAX 254u
#define DEM_EXT_CLEAR_MAX 255u
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
#define DEM_EXT_MONITOR_0 244u
#define DEM_EXT_MONITOR_1 245u
static inline boolean Dem_WordElement(uint32 kind)
{
    return (kind == DEM_EXT_MONITOR_0) || (kind == DEM_EXT_MONITOR_1);
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
#define DEM_EXT_ASSOCIATED_ID 246u
_Static_assert(((AOSAR_DEM_ASSOCIATED_ID_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_ASSOCIATED_ID_COUNT) <=
                    (AOSAR_DEM_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemAssociatedIds) ==
                    (AOSAR_DEM_ASSOCIATED_ID_COUNT)),
               "Invalid Dem associated ID count");
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
#define DEM_EXT_FIRST_ACTIVE 247u
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_SIGNIFICANCE
#define DEM_EXT_SIGNIFICANCE 248u

static inline Aosar_DemSignificanceType Dem_Significance(uint32 dtc)
{
    return Aosar_DemDtcAttributes[Aosar_DemDtcs[dtc].AttributesIndex]
        .Significance;
}
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#define DEM_EXT_CURRENT_FDC 0u
#define DEM_EXT_AGING_UP   1u
#define DEM_EXT_AGING_DOWN 2u
#define DEM_EXT_OVERFLOW   3u
#define DEM_EXT_PRIORITY   4u
#ifdef AOSAR_DEM_OCCURRENCE
#define DEM_EXT_OCCURRENCE 5u
#define DEM_EXT_LAST       DEM_EXT_OCCURRENCE
#else
#define DEM_EXT_LAST DEM_EXT_PRIORITY
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
_Static_assert(((AOSAR_DEM_EXTENDED_ELEMENT_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) <= 65535u) &&
                   (DEM_TABLE_LENGTH(Aosar_DemExtendedElements) ==
                    (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)),
               "Invalid Dem extended element count");
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
_Static_assert(((AOSAR_DEM_MONITOR_DATA_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_MONITOR_DATA_COUNT) <=
                    (AOSAR_DEM_EVENT_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemMonitorDataIndices) ==
                    (AOSAR_DEM_MONITOR_DATA_COUNT)),
               "Invalid Dem monitor data count");
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
#if !defined(AOSAR_DEM_FREEZE_RECORD_COUNT) || \
    !defined(AOSAR_DEM_MONITOR_DATA_COUNT)
#error "Dem monitor frame readers require configured records and monitor data"
#else
_Static_assert(((AOSAR_DEM_FREEZE_MONITOR_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_FREEZE_MONITOR_COUNT) <=
                    (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemFreezeMonitorIndices) ==
                    (AOSAR_DEM_FREEZE_MONITOR_COUNT)),
               "Invalid Dem monitor frame reader count");
#endif /* Reader prerequisites */
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */

/* Only use checked DTC and attribute indices. */
static inline uint32 Dem_MemoryOf(uint32 dtc)
{
    return Aosar_DemDtcAttributes[Aosar_DemDtcs[dtc].AttributesIndex]
        .MemoryIndex;
}

/* SWS_Dem_01291..01294. The generated UDS table provides both fields.
 * The compact table omits them. The severity-only table defines just
 * the zero severity constant and has no functional unit columns. */
static inline uint8 Dem_Severity(uint32 dtc)
{
#ifdef AOSAR_DEM_SEVERITY_NO_SEVERITY
    if (Aosar_DemDtcs[dtc].HasSeverity) {
        return Aosar_DemDtcs[dtc].Severity;
    }
#else
    (void)dtc;
#endif /* defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) */
    return 0u;
}

static inline uint8 Dem_FunctionalUnit(uint32 dtc)
{
#ifdef AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY
    if (Aosar_DemDtcs[dtc].HasFunctionalUnit) {
        return Aosar_DemDtcs[dtc].FunctionalUnit;
    }
#else
    (void)dtc;
#endif /* defined(AOSAR_DEM_SEVERITY_CHECK_IMMEDIATELY) */
    return 0u;
}

/* Admission and extended data share the configured priority. */
static inline uint8 Dem_Priority(uint32 dtc)
{
    return Aosar_DemDtcAttributes[Aosar_DemDtcs[dtc].AttributesIndex].Priority;
}

#if defined(AOSAR_NATIVE_DEM_NVM) || ((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF)
/* Count distinct mapped codes per origin. Pass a non-null array with
 * one zero per destination. Split the bitmap into 256-byte windows. */
static inline void Dem_CountMapped(uint16 *mapped)
{
    for (uint32 base = 0u; base < (AOSAR_DEM_DTC_COUNT); base += 2048u) {
        uint8 seen[256] = { 0u };
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const uint32 dtc = Aosar_DemEventDtcs[i].DtcIndex;
            if ((dtc >= base) && (dtc < (base + 2048u))) {
                const uint32 byte = (dtc - base) / 8u;
                const uint8 bit = (uint8)(1u << (dtc % 8u));
                if ((seen[byte] & bit) == 0u) {
                    seen[byte] |= bit;
                    ++mapped[Dem_MemoryOf(dtc)];
                }
            }
        }
    }
}
#endif /* Persistent status or no event combination */

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT)
/* Fill one 2048-code window of a sorted data table. */
static inline void Dem_MappedWindow(uint32 base, uint8 *seen)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const uint32 dtc = Aosar_DemEventDtcs[i].DtcIndex;
        if ((dtc >= base) && (dtc < (base + 2048u))) {
            seen[(dtc - base) / 8u] |= (uint8)(1u << (dtc % 8u));
        }
    }
}
#endif /* Freeze frames or extended data */

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
_Static_assert(((uint32)AOSAR_DEM_FF_RECNUM_CALCULATED == 0u) &&
                   ((uint32)AOSAR_DEM_FF_RECNUM_CONFIGURED == 1u),
               "Invalid Dem freeze frame numbering");
_Static_assert(((AOSAR_DEM_FREEZE_ELEMENT_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_FREEZE_ELEMENT_COUNT) <= 65535u) &&
                   ((AOSAR_DEM_FREEZE_BYTES) > 0u) &&
                   ((uint64)(AOSAR_DEM_FREEZE_BYTES) <= 65535u) &&
                   (DEM_TABLE_LENGTH(Aosar_DemFreezeElements) ==
                    (AOSAR_DEM_FREEZE_ELEMENT_COUNT)),
               "Invalid Dem freeze frame dimensions");

/* Lower bound on DTC only. DID order follows configuration indices. */
static inline uint32 Dem_FrameStart(uint32 dtc)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_FREEZE_ELEMENT_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemFreezeElements[mid].DtcIndex < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
/* Both lists use increasing event IDs. Compute one sample width, not
 * the sum of all reserved records for the DTC. */
static inline boolean Dem_ValidPrestore(void)
{
    uint32 link = 0u;
    uint32 largest = 0u;
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    uint32 saved = 0u;
    uint32 bytes = 0u;
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_EVENT_COUNT); ++i) {
        const uint16 id = Aosar_DemPrestoreEvents[i];
        while ((link < (AOSAR_DEM_EVENT_DTC_COUNT)) &&
               (Aosar_DemEventDtcs[link].EventId < id)) {
            ++link;
        }
        if ((link == (AOSAR_DEM_EVENT_DTC_COUNT)) ||
            (Aosar_DemEventDtcs[link].EventId != id)) {
            return FALSE;
        }
        const uint32 dtc = Aosar_DemEventDtcs[link].DtcIndex;
        const uint32 first = Dem_FrameStart(dtc);
        const uint32 end = Dem_FrameStart(dtc + 1u);
        if (first == end) {
            return FALSE;
        }
        const Aosar_DemFreezeElementType *last =
            &Aosar_DemFreezeElements[end - 1u];
        const uint32 width = (uint32)last->Offset + last->Size -
                             Aosar_DemFreezeElements[first].Offset;
        if (width > largest) {
            largest = width;
        }
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
        if ((saved < (AOSAR_DEM_PRESTORE_NVM_COUNT)) &&
            (Aosar_DemPrestoreNvMEvents[saved] == id)) {
            bytes += 1u + width;
            ++saved;
        }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
        ++link;
    }
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    if ((saved != (AOSAR_DEM_PRESTORE_NVM_COUNT)) ||
        (bytes != DEM_PRESTORE_BYTES)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    return largest == (AOSAR_DEM_PRESTORE_WIDTH);
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

/* Preserve both reference orders. A DID cannot resume after another DID.
 * Bound the duplicate check to this DTC's 255 elements. */
static inline boolean Dem_ValidFrameRow(uint32 first, uint32 index)
{
    const uint16 id = Aosar_DemFreezeElements[index].DataId;
    if ((index - first) >= 255u) {
        return FALSE;
    }
    if ((index > first) && (Aosar_DemFreezeElements[index - 1u].DataId != id)) {
        for (uint32 i = first; i < index; ++i) {
            if (Aosar_DemFreezeElements[i].DataId == id) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
/* Records are sorted by DTC, then by configuration INDEX, not number. */
static inline uint32 Dem_RecordStart(uint32 dtc)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_FREEZE_RECORD_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemFreezeRecords[mid].DtcIndex < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}

static inline boolean Dem_FrameRequested(uint32 dtc, uint8 triggers)
{
    const uint32 end = Dem_RecordStart(dtc + 1u);
    for (uint32 i = Dem_RecordStart(dtc); i < end; ++i) {
        if ((Aosar_DemFreezeRecords[i].Trigger & triggers) != 0u) {
            return TRUE;
        }
    }
    return FALSE;
}

/* ECUC_Dem_00777. DTC order also groups memory origins. Keep the INDEX
 * order within each DTC. Record zero belongs to WWH-OBD. */
static inline boolean Dem_ValidRecords(void)
{
    uint32 previous = 0u;
    uint32 origin = AOSAR_DEM_DTC_MEMORY_COUNT;
    uint8 seen[32] = { 0u };
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    boolean threshold = FALSE;
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
    for (uint32 i = 0u; i < (AOSAR_DEM_FREEZE_RECORD_COUNT); ++i) {
        const Aosar_DemFreezeRecordType *record = &Aosar_DemFreezeRecords[i];
        const uint32 dtc = record->DtcIndex;
        const uint32 number = record->RecordNumber;
        /* ECUC_Dem_00803. One trigger per record. */
        const uint8 trigger = record->Trigger;
        if ((dtc >= (AOSAR_DEM_DTC_COUNT)) || (dtc < previous) ||
            (number == 0u) || (number == 255u) ||
            ((trigger != 1u) && (trigger != 2u) && (trigger != 4u) &&
             (trigger != 8u) && (trigger != DEM_FRAME_THRESHOLD) &&
             (trigger != DEM_FRAME_EVERY))) {
            return FALSE;
        }
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
        if (trigger == DEM_FRAME_THRESHOLD) {
            threshold = TRUE;
        }
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
        previous = dtc;
        const uint32 memory = Dem_MemoryOf(dtc);
        if (memory != origin) {
            origin = memory;
            for (uint32 j = 0u; j < 32u; ++j) {
                seen[j] = 0u;
            }
        }
        const uint8 bit = (uint8)(1u << (number % 8u));
        if ((seen[number / 8u] & bit) != 0u) {
            return FALSE;
        }
        seen[number / 8u] |= bit;
    }
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    return threshold == (DEM_ORDERED_BASE == 17u);
#else
    return TRUE;
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
}
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */

/* SWS_Dem_CONSTR_06127 and 06129. Offsets describe the first record.
 * Each following record reserves the same contiguous span. */
static inline boolean Dem_ValidFrames(void)
{
    uint32 row = 0u;
    uint32 bytes = 0u;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    uint32 record = 0u;
    if (!Dem_ValidRecords()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    uint32 remaining = 0u;
    boolean multiple = FALSE;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        if (Aosar_DemFreezeLimits[i] != 0u) {
            ++remaining;
            if (Aosar_DemFreezeLimits[i] > 1u) {
                multiple = TRUE;
            }
        }
    }
    if (!multiple) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
    while (row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) {
        const uint32 base = Aosar_DemFreezeElements[row].DtcIndex;
        uint8 seen[256] = { 0u };
        Dem_MappedWindow(base, seen);
        do {
            const uint32 first = row;
            const uint32 dtc = Aosar_DemFreezeElements[row].DtcIndex;
            if ((dtc >= (AOSAR_DEM_DTC_COUNT)) ||
                ((row > 0u) &&
                 (dtc <= Aosar_DemFreezeElements[row - 1u].DtcIndex)) ||
                ((seen[(dtc - base) / 8u] & (uint8)(1u << (dtc % 8u))) == 0u)) {
                return FALSE;
            }
            const Aosar_DemMemoryType *memory =
                &Aosar_DemMemories[Dem_MemoryOf(dtc)];
            if (memory->Trigger != AOSAR_DEM_TRIGGER_ON_TEST_FAILED) {
                return FALSE;
            }
            uint32 limit;
            if (memory->Numeration == AOSAR_DEM_FF_RECNUM_CALCULATED) {
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
                limit = Aosar_DemFreezeLimits[dtc];
                if (limit != 0u) {
                    --remaining;
                }
#else
                limit = 1u;
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
            } else if (memory->Numeration == AOSAR_DEM_FF_RECNUM_CONFIGURED) {
                const uint32 start = record;
                while ((record < (AOSAR_DEM_FREEZE_RECORD_COUNT)) &&
                       (Aosar_DemFreezeRecords[record].DtcIndex == dtc)) {
                    ++record;
                }
                limit = record - start;
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            } else {
                return FALSE;
            }
            if (limit == 0u) {
                return FALSE;
            }
            do {
                const Aosar_DemFreezeElementType *item =
                    &Aosar_DemFreezeElements[row];
                if ((item->Size == 0u) || (item->Offset != bytes) ||
                    !Dem_ValidFrameRow(first, row)) {
                    return FALSE;
                }
                bytes += item->Size;
                ++row;
            } while ((row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) &&
                     (Aosar_DemFreezeElements[row].DtcIndex == dtc));
            const uint32 width = bytes - Aosar_DemFreezeElements[first].Offset;
            bytes += (limit - 1u) * width;
        } while ((row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) &&
                 (Aosar_DemFreezeElements[row].DtcIndex < (base + 2048u)));
    }
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    if (remaining != 0u) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (record != (AOSAR_DEM_FREEZE_RECORD_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    return bytes == (AOSAR_DEM_FREEZE_BYTES);
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
/* Equal adjacent keys form one record in reference index order. */
static inline uint32 Dem_RecordLength(uint32 start)
{
    const Aosar_DemExtendedElementType *first =
        &Aosar_DemExtendedElements[start];
    uint32 end = start + 1u;
    while (
        (end < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
        (Aosar_DemExtendedElements[end].DtcIndex == first->DtcIndex) &&
        (Aosar_DemExtendedElements[end].RecordNumber == first->RecordNumber)) {
        ++end;
    }
    return end - start;
}

/* Lower bound on the DTC and record pair. A record can span 255 rows. */
static inline uint32 Dem_FirstElement(uint32 dtc, uint8 number)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_EXTENDED_ELEMENT_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const Aosar_DemExtendedElementType *row =
            &Aosar_DemExtendedElements[mid];
        if ((row->DtcIndex < dtc) ||
            ((row->DtcIndex == dtc) && (row->RecordNumber < number))) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}

/* An exact lookup must not accept the next record or the next DTC. */
static inline uint32 Dem_ExactRecord(uint32 dtc, uint8 number)
{
    const uint32 start = Dem_FirstElement(dtc, number);
    if ((start < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
        (Aosar_DemExtendedElements[start].DtcIndex == dtc) &&
        (Aosar_DemExtendedElements[start].RecordNumber == number)) {
        return start;
    }
    return AOSAR_DEM_EXTENDED_ELEMENT_COUNT;
}

#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
/* Selectors 1..5 retain their meaning with or without occurrence support. */
#define DEM_EXT_FIRST_READER 6u
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 238u,
               "Dem monitor data overlap external readers");
#elif defined(AOSAR_DEM_ASSOCIATED_ID_COUNT)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 240u,
               "Dem associated IDs overlap external readers");
#elif defined(AOSAR_DEM_AGING_FIRST_ACTIVE)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 241u,
               "Dem first active aging overlaps external readers");
#elif defined(AOSAR_DEM_SIGNIFICANCE)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 242u,
               "Dem significance overlaps external readers");
#elif defined(AOSAR_DEM_TESTED_CYCLES)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 243u,
               "Dem tested cycles overlap external readers");
#elif defined(AOSAR_DEM_CYCLE_COUNTERS)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 245u,
               "Dem cycle counters overlap external readers");
#elif defined(AOSAR_DEM_FDC_MAXIMA)
_Static_assert((AOSAR_DEM_EXTERNAL_READER_COUNT) <= 248u,
               "Dem FDC maxima overlap external readers");
#endif /* Reserved selectors */

static inline boolean Dem_ReaderElement(uint32 kind)
{
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_MONITOR_0);
#elif defined(AOSAR_DEM_ASSOCIATED_ID_COUNT)
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_ASSOCIATED_ID);
#elif defined(AOSAR_DEM_AGING_FIRST_ACTIVE)
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_FIRST_ACTIVE);
#elif defined(AOSAR_DEM_SIGNIFICANCE)
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_SIGNIFICANCE);
#elif defined(AOSAR_DEM_CYCLE_COUNTERS)
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_CYCLE_START);
#elif defined(AOSAR_DEM_FDC_MAXIMA)
    return (kind >= DEM_EXT_FIRST_READER) && (kind < DEM_EXT_CYCLE_MAX);
#else
    return kind >= DEM_EXT_FIRST_READER;
#endif /* Reserved selectors */
}

#define DEM_EXT_THRESHOLD    0x10u
#define DEM_EXT_PASSED       0x40u
_Static_assert(((AOSAR_DEM_EXTERNAL_RECORD_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_EXTERNAL_RECORD_COUNT) <=
                    (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemExternalRecords) ==
                    (AOSAR_DEM_EXTERNAL_RECORD_COUNT)) &&
                   ((AOSAR_DEM_EXTERNAL_READER_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_EXTERNAL_READER_COUNT) <= 250u) &&
                   (DEM_TABLE_LENGTH(Aosar_DemExternalSizes) ==
                    (AOSAR_DEM_EXTERNAL_READER_COUNT)) &&
                   ((AOSAR_DEM_EXTERNAL_BYTES) > 0u) &&
                   ((uint64)(AOSAR_DEM_EXTERNAL_BYTES) <= 65535u),
               "Invalid Dem external record dimensions");

/* Lower bound on the first element of each stored record. */
static inline uint32 Dem_ExternalIndex(uint32 start)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_EXTERNAL_RECORD_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemExternalRecords[mid].First < start) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}

static inline uint32 Dem_ExternalStart(uint32 dtc)
{
    return Dem_ExternalIndex(Dem_FirstElement(dtc, 0u));
}

static inline boolean Dem_ExternalRequested(uint32 dtc, uint8 mask)
{
    const uint32 end = Dem_ExternalStart(dtc + 1u);
    for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
        if ((Aosar_DemExternalRecords[i].Trigger & mask) != 0u) {
            return TRUE;
        }
    }
    return FALSE;
}

/* One policy for the whole record, including mixed internal/external rows.
 * As for frames, support destinations storing on test failure. */
static inline boolean Dem_ValidExternal(uint32 record, uint32 start,
                                        uint32 base, uint32 offset)
{
    if (record >= (AOSAR_DEM_EXTERNAL_RECORD_COUNT)) {
        return FALSE;
    }
    const Aosar_DemExternalRecordType *row = &Aosar_DemExternalRecords[record];
    const uint32 dtc = Aosar_DemExtendedElements[start].DtcIndex;
    const uint8 trigger = row->Trigger;
    if ((row->First != start) || (row->Offset != offset) ||
        (Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger !=
         AOSAR_DEM_TRIGGER_ON_TEST_FAILED) ||
        ((trigger != 1u) && (trigger != 4u) && (trigger != 8u) &&
         (trigger != DEM_EXT_THRESHOLD) && (trigger != DEM_EXT_PASSED))) {
        return FALSE;
    }
    if (base != start) {
        const uint32 previous = Dem_ExternalIndex(base);
        if ((previous >= record) ||
            (Aosar_DemExternalRecords[previous].First != base) ||
            (Aosar_DemExternalRecords[previous].Trigger != trigger) ||
            (Aosar_DemExternalRecords[previous].Update != row->Update)) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

/* Check the sorted keys in windows like Dem_CountMapped. This avoids
 * rescanning every event for each configured DTC. */
static inline boolean Dem_ExtendedLinks(void)
{
    uint32 row = 0u;
    while (row < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) {
        const uint32 base = Aosar_DemExtendedElements[row].DtcIndex;
#ifdef AOSAR_DEM_CYCLE_COUNTERS
        /* Keep the same 256-byte budget. Zero means unmapped, 1..256
         * identify a cycle and 257 marks conflicting member cycles. */
        uint16 cycles[128] = { 0u };
        const uint32 end = base + 128u;
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            if ((link->DtcIndex >= base) && (link->DtcIndex < end)) {
                const uint32 pos = link->DtcIndex - base;
                const uint32 event = link->EventIndex;
                const uint32 cycle =
                    (uint32)Aosar_DemEventCycles[event].CycleIndex + 1u;
                if (cycles[pos] == 0u) {
                    cycles[pos] = (uint16)cycle;
                } else if (cycles[pos] != cycle) {
                    cycles[pos] = 257u;
                } else {
                    /* Same owner cycle. */
                }
            }
        }
#else
        const uint32 end = base + 2048u;
        uint8 seen[256] = { 0u };
        Dem_MappedWindow(base, seen);
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
        do {
#ifdef AOSAR_DEM_CYCLE_COUNTERS
            const Aosar_DemExtendedElementType *element =
                &Aosar_DemExtendedElements[row];
            const uint16 cycle = cycles[element->DtcIndex - base];
            if ((cycle == 0u) ||
                ((cycle > 256u) && Dem_CycleElement(element->Element))) {
                return FALSE;
            }
#else
            const uint32 dtc = Aosar_DemExtendedElements[row].DtcIndex;
            if ((seen[(dtc - base) / 8u] & (uint8)(1u << (dtc % 8u))) == 0u) {
                return FALSE;
            }
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
            ++row;
        } while ((row < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
                 (Aosar_DemExtendedElements[row].DtcIndex < end));
    }
    return TRUE;
}

/* ECUC_Dem_00666 and ECUC_Dem_00771. Within an origin, DTCs sharing a
 * number must reference the same sequence. Store one-based row offsets. */
static inline boolean Dem_ValidExtended(void)
{
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
    boolean hasMonitorReader = FALSE;
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */

#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    uint32 ids = 0u;
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    boolean hasFirstActive = FALSE;
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_SIGNIFICANCE
    boolean hasSignificance = FALSE;
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_CURRENT_FDC
    boolean hasCurrentFdc = FALSE;
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */
#ifdef AOSAR_DEM_FDC_MAXIMA
    boolean hasMaxima = FALSE;
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    boolean hasCounters = FALSE;
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
    boolean hasOccurrence = FALSE;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    uint32 record = 0u;
    uint32 bytes = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EXTERNAL_READER_COUNT); ++i) {
        if (Aosar_DemExternalSizes[i] == 0u) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    uint16 first[DEM_EXTENDED_USER_LAST] = { 0u };
    uint32 start = 0u;
    while (start < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) {
        const Aosar_DemExtendedElementType *row =
            &Aosar_DemExtendedElements[start];
        const uint32 dtc = row->DtcIndex;
        const uint32 number = row->RecordNumber;
        const uint32 length = Dem_RecordLength(start);
        if ((dtc >= (AOSAR_DEM_DTC_COUNT)) || (number == 0u) ||
            (number > DEM_EXTENDED_USER_LAST) ||
            ((number > DEM_EXTENDED_LAST) && (Dem_MemoryOf(dtc) == 0u)) ||
            (length > 255u)) {
            return FALSE;
        }
        if (start > 0u) {
            const Aosar_DemExtendedElementType *prev =
                &Aosar_DemExtendedElements[start - 1u];
            if ((dtc < prev->DtcIndex) ||
                ((dtc == prev->DtcIndex) && (number <= prev->RecordNumber))) {
                return FALSE;
            }
        }
        const uint32 saved = first[number - 1u];
        uint32 base = start;
        if ((saved != 0u) &&
            (Dem_MemoryOf(Aosar_DemExtendedElements[saved - 1u].DtcIndex) ==
             Dem_MemoryOf(dtc))) {
            base = saved - 1u;
            if (Dem_RecordLength(base) != length) {
                return FALSE;
            }
        } else {
            first[number - 1u] = (uint16)(start + 1u);
        }
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
        boolean monitorReader = FALSE;
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
        const uint32 offset = bytes;
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
        for (uint32 i = 0u; i < length; ++i) {
            const uint8 kind = Aosar_DemExtendedElements[start + i].Element;
            if (kind != Aosar_DemExtendedElements[base + i].Element) {
                return FALSE;
            }
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
            if (Dem_ReaderElement(kind)) {
                const uint32 reader = (uint32)kind - DEM_EXT_FIRST_READER;
                if (reader >= (AOSAR_DEM_EXTERNAL_READER_COUNT)) {
                    return FALSE;
                }
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
                if (Dem_UsesMonitor(reader)) {
                    monitorReader = TRUE;
                }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
                bytes += Aosar_DemExternalSizes[reader];
                continue;
            }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
            if (Dem_WordElement(kind)) {
                continue;
            }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
            if (kind == DEM_EXT_ASSOCIATED_ID) {
                /* One common value per referencing DTC, in element order. */
                if ((ids == 0u) ||
                    (Aosar_DemAssociatedIds[ids - 1u].DtcIndex != dtc)) {
                    if ((ids >= (AOSAR_DEM_ASSOCIATED_ID_COUNT)) ||
                        (Aosar_DemAssociatedIds[ids].DtcIndex != dtc)) {
                        return FALSE;
                    }
                    ++ids;
                }
                continue;
            }
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
            if (kind == DEM_EXT_FIRST_ACTIVE) {
                hasFirstActive = TRUE;
                continue;
            }
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_SIGNIFICANCE
            if (kind == DEM_EXT_SIGNIFICANCE) {
                /* ECUC_Dem_00779. Check each owner of a shared record. */
                const Aosar_DemSignificanceType value = Dem_Significance(dtc);
                if ((value != AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT) &&
                    (value != AOSAR_DEM_EVENT_SIGNIFICANCE_OCCURRENCE)) {
                    return FALSE;
                }
                hasSignificance = TRUE;
                continue;
            }
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_CURRENT_FDC
            if (kind == DEM_EXT_CURRENT_FDC) {
                hasCurrentFdc = TRUE;
                continue;
            }
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */
#ifdef AOSAR_DEM_FDC_MAXIMA
            if (kind >= DEM_EXT_CYCLE_MAX) {
                hasMaxima = TRUE;
                continue;
            }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
            if (Dem_CycleElement(kind)) {
#ifdef AOSAR_DEM_TESTED_CYCLES
                if (kind <= DEM_EXT_TESTED_FIRST) {
                    hasCounters = TRUE;
                }
#else
                hasCounters = TRUE;
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
                continue;
            }
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
            if ((kind < DEM_EXT_AGING_UP) || (kind > DEM_EXT_LAST)) {
                return FALSE;
            }
#ifdef AOSAR_DEM_OCCURRENCE
            if (kind == DEM_EXT_OCCURRENCE) {
                hasOccurrence = TRUE;
            }
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        }
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
        if (bytes != offset) {
            if (!Dem_ValidExternal(record, start, base, offset)) {
                return FALSE;
            }
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
            if (monitorReader) {
                /* Only triggers with one initiating report per batch. */
                const uint8 trigger = Aosar_DemExternalRecords[record].Trigger;
                if ((trigger != 4u) && (trigger != DEM_EXT_THRESHOLD)) {
                    return FALSE;
                }
                hasMonitorReader = TRUE;
            }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
            ++record;
        }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
        start += length;
    }
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    if ((record != (AOSAR_DEM_EXTERNAL_RECORD_COUNT)) ||
        (bytes != (AOSAR_DEM_EXTERNAL_BYTES))) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
    if (!hasMonitorReader) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    if (ids != (AOSAR_DEM_ASSOCIATED_ID_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    if (!hasFirstActive) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_SIGNIFICANCE
    if (!hasSignificance) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_CURRENT_FDC
    if (!hasCurrentFdc) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_CURRENT_FDC) */
#ifdef AOSAR_DEM_FDC_MAXIMA
    if (!hasMaxima) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    if (!hasCounters) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
    return hasOccurrence;
#else
    return TRUE;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
}
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
/* Merge consumers in DTC order. Each source must cover at least one
 * element and a DTC used in both tables needs just one source. */
static inline boolean Dem_ValidMonitorSources(void)
{
    uint32 sources = 0u;
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    uint32 element = 0u;
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
    uint32 frame = 0u;
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
    for (uint32 dtc = 0u; dtc < (AOSAR_DEM_DTC_COUNT); ++dtc) {
        boolean needsWords = FALSE;
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
        while (frame < (AOSAR_DEM_FREEZE_MONITOR_COUNT)) {
            const uint32 row = Aosar_DemFreezeMonitorIndices[frame];
            if ((row >= (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) ||
                ((frame != 0u) &&
                 (row <= Aosar_DemFreezeMonitorIndices[frame - 1u]))) {
                return FALSE;
            }
            if (Aosar_DemFreezeElements[row].DtcIndex != dtc) {
                break;
            }
            needsWords = TRUE;
            ++frame;
        }
        /* All records of this DTC share the same elements. Only FDC,
         * TFTOC and pending have one initiating report per batch. */
        if (needsWords &&
            ((Aosar_DemMemories[Dem_MemoryOf(dtc)].Numeration !=
              AOSAR_DEM_FF_RECNUM_CONFIGURED) ||
             Dem_FrameRequested(dtc, 1u | 8u | DEM_FRAME_EVERY))) {
            return FALSE;
        }
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
        while ((element < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
               (Aosar_DemExtendedElements[element].DtcIndex == dtc)) {
            const uint32 kind = Aosar_DemExtendedElements[element].Element;
            if (Dem_WordElement(kind)) {
                needsWords = TRUE;
            }
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
            if (Dem_ReaderElement(kind) &&
                Dem_UsesMonitor(kind - DEM_EXT_FIRST_READER)) {
                needsWords = TRUE;
            }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
            ++element;
        }
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
        if (needsWords) {
            if (sources >= (AOSAR_DEM_MONITOR_DATA_COUNT)) {
                return FALSE;
            }
            const uint32 index = Aosar_DemMonitorDataIndices[sources];
            if (index >= (AOSAR_DEM_EVENT_DTC_COUNT)) {
                return FALSE;
            }
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[index];
            if ((link->DtcIndex != dtc) ||
                (Aosar_DemEvents[link->EventIndex].ReportingType !=
                 AOSAR_DEM_WITH_MONITOR_DATA)) {
                return FALSE;
            }
            ++sources;
        }
    }
    return sources == (AOSAR_DEM_MONITOR_DATA_COUNT);
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

#if defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
static inline boolean Dem_NeedsLimits(const Aosar_DemEventDtcType *link)
{
    return Aosar_DemEventCycles[link->EventIndex].Adaptable &&
           (Aosar_DemMemories[Dem_MemoryOf(link->DtcIndex)].Occurrence ==
            AOSAR_DEM_PROCESS_OCCCTR_CDTC);
}
#endif /* Ordered occurrence counters */

#if defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) || \
    defined(AOSAR_DEM_DATA_CHANGE_COUNT)
/* ECUC_Dem_00606, 00607. One binding per mapped event, in mapping order. */
static inline boolean Dem_ValidLinkIndices(const uint16 *indices, uint32 count)
{
    for (uint32 i = 0u; i < count; ++i) {
        if ((indices[i] >= (AOSAR_DEM_EVENT_DTC_COUNT)) ||
            ((i > 0u) && (indices[i] <= indices[i - 1u]))) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* Event callbacks using the DTC mapping */

/* Check memory-scoped order, then event order and optional uniqueness. */
static inline boolean Dem_ValidDtcs(void)
{
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    if (!Dem_ValidLinkIndices(Aosar_DemClearAllowedIndices,
                              AOSAR_DEM_CLEAR_ALLOWED_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
    if (!Dem_ValidLinkIndices(Aosar_DemDataChangeIndices,
                              AOSAR_DEM_DATA_CHANGE_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        const Aosar_DemMemoryType *m = &Aosar_DemMemories[i];
#ifdef AOSAR_DEM_OCCURRENCE
        if ((m->Occurrence != AOSAR_DEM_PROCESS_OCCCTR_TF) &&
            (m->Occurrence != AOSAR_DEM_PROCESS_OCCCTR_CDTC)) {
            return FALSE;
        }
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        if ((m->Capacity == 0u) || (m->UserDefined != (i != 0u)) ||
            ((i == 0u) && (m->Identifier != 0u)) ||
            ((i > 1u) &&
             (m->Identifier <= Aosar_DemMemories[i - 1u].Identifier)) ||
            ((m->Displacement != AOSAR_DEM_DISPLACEMENT_NONE) &&
             (m->Displacement != AOSAR_DEM_DISPLACEMENT_FULL) &&
             (m->Displacement != AOSAR_DEM_DISPLACEMENT_PRIO_OCC)) ||
            ((m->Trigger != AOSAR_DEM_TRIGGER_ON_TEST_FAILED) &&
             (m->Trigger != AOSAR_DEM_TRIGGER_ON_CONFIRMED) &&
             (m->Trigger != AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD))) {
            return FALSE;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_ATTRIBUTE_COUNT); ++i) {
        if ((Aosar_DemDtcAttributes[i].MemoryIndex >=
             (AOSAR_DEM_DTC_MEMORY_COUNT)) ||
            (Aosar_DemDtcAttributes[i].Priority == 0u)) {
            return FALSE;
        }
    }
    uint32 prior = 0u;
    uint32 code = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        const Aosar_DemDtcType *dtc = &Aosar_DemDtcs[i];
#ifdef AOSAR_DEM_SEVERITY_NO_SEVERITY
        /* SWS_Dem_00937. No WWH-OBD class bits in the UDS tables. */
        if (dtc->HasSeverity && (dtc->Severity != 0u) &&
            (dtc->Severity != 0x20u) && (dtc->Severity != 0x40u) &&
            (dtc->Severity != 0x80u)) {
            return FALSE;
        }
#endif /* defined(AOSAR_DEM_SEVERITY_NO_SEVERITY) */
        if ((dtc->AttributesIndex >= (AOSAR_DEM_DTC_ATTRIBUTE_COUNT)) ||
            (dtc->Value < 256u) || (dtc->Value >= 0xffffffu)) {
            return FALSE;
        }
        const uint32 memory = Dem_MemoryOf(i);
        if ((memory < prior) || ((memory == prior) && (dtc->Value <= code))) {
            return FALSE;
        }
        code = dtc->Value;
        prior = memory;
    }
#if defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    uint32 limits = 0u;
#endif /* Ordered occurrence counters */
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if ((link->EventId <= previous) ||
            (link->EventIndex >= (AOSAR_DEM_EVENT_COUNT)) ||
            (link->EventId != Aosar_DemEvents[link->EventIndex].EventId) ||
            (link->DtcIndex >= (AOSAR_DEM_DTC_COUNT))) {
            return FALSE;
        }
#if defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
        if (Dem_NeedsLimits(link)) {
            ++limits;
        }
#endif /* Ordered occurrence counters */
        previous = link->EventId;
    }
#if defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    if (limits != DEM_LIMIT_ROWS) {
        return FALSE;
    }
#endif /* Ordered occurrence counters */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    if (!Dem_ValidFrames()) {
        return FALSE;
    }
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    if (!Dem_ValidPrestore()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    if (!Dem_ValidExtended() || !Dem_ExtendedLinks()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    if (!Dem_ValidMonitorSources()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    uint32 capacity = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        capacity += Aosar_DemMemories[i].Capacity;
    }
    if (capacity != (AOSAR_DEM_NVM_ENTRY_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#if defined(AOSAR_DEM_NVM_ENTRY_COUNT) || defined(DEM_HAS_IMMEDIATE)
    if (Aosar_DemDtcLayoutId != (AOSAR_DEM_NVM_CONFIG)) {
        return FALSE;
    }
#endif /* Ordered entries or first occurrence */
#if (defined(AOSAR_NATIVE_DEM_NVM) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)) || \
    ((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF)
    uint16 mapped[AOSAR_DEM_DTC_MEMORY_COUNT] = { 0u };
    Dem_CountMapped(mapped);
#if defined(AOSAR_NATIVE_DEM_NVM) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    /* DMC v2-v5 cannot distinguish displaced and resident histories. */
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        if (mapped[i] > Aosar_DemMemories[i].Capacity) {
            return FALSE;
        }
    }
#endif /* Legacy state block */
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF
    uint32 codes = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        codes += mapped[i];
    }
    if (codes != (AOSAR_DEM_EVENT_DTC_COUNT)) {
        return FALSE;
    }
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF */
#endif /* Legacy storage or no event combination */
    return TRUE;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_NATIVE_DEM_DTC
/* Records can request admission before the normal storage trigger. */
static inline boolean Dem_FdcSource(uint32 dtc)
{
#ifdef DEM_FRAME_FDC
    if (Dem_FrameRequested(dtc, DEM_FRAME_THRESHOLD)) {
        return TRUE;
    }
#endif /* defined(DEM_FRAME_FDC) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    if (Dem_ExternalRequested(dtc, DEM_EXT_THRESHOLD)) {
        return TRUE;
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    return Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger ==
           AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#if defined(AOSAR_DEM_COUNTER_FDC) || defined(AOSAR_DEM_TIME_FDC)
/* SWS_Dem_CONSTR_06151 and SWS_Dem_CONSTR_06155. A shared class needs
 * only one FDC owner, a memory, a freeze frame or an extended record.
 * Each index uses bit 0 for counters and bit 1 for timers.
 * Limit temporary storage to 256 bytes across the full class range. */
static inline boolean Dem_ValidFdc(void)
{
    const uint32 counters = AOSAR_DEM_COUNTER_CLASS_COUNT;
    const uint32 timers = AOSAR_DEM_TIME_CLASS_COUNT;
    const uint32 count = (counters > timers) ? counters : timers;
    for (uint32 base = 0u; base < count; base += 256u) {
        const uint32 end = base + 256u;
        uint8 users[256] = { 0u };
#ifdef AOSAR_NATIVE_DEM_DTC
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            const Aosar_DemEventConfigType *event =
                &Aosar_DemEvents[link->EventIndex];
            const uint32 index = event->ClassIndex;
            if ((index >= base) && (index < end) &&
                Dem_FdcSource(link->DtcIndex)) {
                if (event->Algorithm == AOSAR_DEM_COUNTER_BASED) {
                    users[index - base] |= 1u;
                } else if (event->Algorithm == AOSAR_DEM_TIME_BASED) {
                    users[index - base] |= 2u;
                } else {
                    /* Internal monitors have no class. */
                }
            }
        }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef AOSAR_DEM_COUNTER_FDC
        for (uint32 i = base; (i < counters) && (i < end); ++i) {
            const Aosar_DemCounterClassType *cfg = &Aosar_DemCounterClasses[i];
            if ((cfg->FdcThreshold != 0) &&
                ((cfg->FdcThreshold < 1) ||
                 (cfg->FdcThreshold > cfg->FailedThreshold) ||
                 ((users[i - base] & 1u) == 0u))) {
                return FALSE;
            }
        }
#endif /* defined(AOSAR_DEM_COUNTER_FDC) */
#ifdef AOSAR_DEM_TIME_FDC
        for (uint32 i = base; (i < timers) && (i < end); ++i) {
            const Aosar_DemTimeClassType *cfg = &Aosar_DemTimeClasses[i];
            if ((cfg->FdcThresholdUs != 0u) &&
                ((cfg->FdcThresholdUs < 1000u) ||
                 (cfg->FdcThresholdUs > cfg->FailedThresholdUs) ||
                 ((users[i - base] & 2u) == 0u))) {
                return FALSE;
            }
        }
#endif /* defined(AOSAR_DEM_TIME_FDC) */
    }
    return TRUE;
}
#endif /* Counter or timer FDC thresholds */

#ifdef DEM_HAS_IMMEDIATE
/* Binary lookup keeps normal scheduled work independent of the number
 * of unrelated immediate strategies. The count denotes a deferred DTC. */
static inline uint32 Dem_FirstIndex(uint32 dtc)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_DTC_IMMEDIATE_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemImmediateDtcs[mid] == dtc) {
            return mid;
        }
        if (Aosar_DemImmediateDtcs[mid] < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return AOSAR_DEM_DTC_IMMEDIATE_COUNT;
}

#endif /* defined(DEM_HAS_IMMEDIATE) */

#if defined(DEM_HAS_IMMEDIATE) || defined(AOSAR_DEM_DTC_AGING_COUNT) || \
    defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
/* FDC records, first writes and aging need a source for each member.
 * An internal monitor supplies its own notification. */
static inline boolean Dem_HasTrigger(uint32 index)
{
#if defined(AOSAR_DEM_COUNTER_FDC) && ((AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u)
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_COUNTER_BASED) {
        const Aosar_DemCounterClassType *cfg =
            &Aosar_DemCounterClasses[Aosar_DemEvents[index].ClassIndex];
        return cfg->FdcThreshold != 0;
    }
#endif /* Counter FDC thresholds */
#if defined(AOSAR_DEM_TIME_FDC) && ((AOSAR_DEM_TIME_CLASS_COUNT) > 0u)
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_TIME_BASED) {
        const Aosar_DemTimeClassType *cfg =
            &Aosar_DemTimeClasses[Aosar_DemEvents[index].ClassIndex];
        return cfg->FdcThresholdUs != 0u;
    }
#endif /* Timer FDC thresholds */
    return Aosar_DemEvents[index].Algorithm == AOSAR_DEM_MONITOR_INTERNAL;
}

/* Called after validating all table indices and class limits. */
static inline boolean Dem_ValidOwner(uint32 dtc)
{
    if (dtc >= (AOSAR_DEM_DTC_COUNT)) {
        return FALSE;
    }
    const boolean fdc = Dem_FdcSource(dtc);
#if defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
    boolean shared = FALSE;
#ifdef DEM_FRAME_FDC
    shared = Dem_FrameRequested(dtc, DEM_FRAME_THRESHOLD);
#endif /* defined(DEM_FRAME_FDC) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    shared = shared || Dem_ExternalRequested(dtc, DEM_EXT_THRESHOLD);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    uint32 cycle = 0u;
#endif /* FDC record sources */
    boolean found = FALSE;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == dtc) {
#if defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
            const uint32 current =
                Aosar_DemEventCycles[link->EventIndex].CycleIndex;
            if (shared && found && (cycle != current)) {
                return FALSE;
            }
#ifndef AOSAR_DEM_MONITOR_DATA_COUNT
            if (shared &&
                (Aosar_DemEvents[link->EventIndex].ReportingType !=
                 AOSAR_DEM_STANDARD_REPORTING)) {
                return FALSE;
            }
#endif /* No monitor data report API */
            cycle = current;
#endif /* FDC record sources */
            found = TRUE;
            if (fdc && !Dem_HasTrigger(link->EventIndex)) {
                return FALSE;
            }
        }
    }
    return found;
}

static inline boolean Dem_ValidTriggers(void)
{
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    uint32 last = AOSAR_DEM_DTC_COUNT;
    for (uint32 i = 0u; i < (AOSAR_DEM_EXTERNAL_RECORD_COUNT); ++i) {
        const Aosar_DemExternalRecordType *row = &Aosar_DemExternalRecords[i];
        const uint32 dtc = Aosar_DemExtendedElements[row->First].DtcIndex;
        if ((row->Trigger == DEM_EXT_THRESHOLD) && (dtc != last)) {
            if (!Dem_ValidOwner(dtc)) {
                return FALSE;
            }
            last = dtc;
        }
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef DEM_FRAME_FDC
    /* One operation cycle governs a combined DTC. All class indices
     * have been validated before inspecting their thresholds. */
    uint32 previous = AOSAR_DEM_DTC_COUNT;
    for (uint32 i = 0u; i < (AOSAR_DEM_FREEZE_RECORD_COUNT); ++i) {
        const Aosar_DemFreezeRecordType *row = &Aosar_DemFreezeRecords[i];
        if ((row->Trigger == DEM_FRAME_THRESHOLD) &&
            (row->DtcIndex != previous)) {
            if (!Dem_ValidOwner(row->DtcIndex)) {
                return FALSE;
            }
            previous = row->DtcIndex;
        }
    }
#endif /* defined(DEM_FRAME_FDC) */
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        const uint32 dtc = Aosar_DemImmediateDtcs[i];
        if (((i > 0u) && (dtc <= Aosar_DemImmediateDtcs[i - 1u])) ||
            !Dem_ValidOwner(dtc)) {
            return FALSE;
        }
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
#ifdef AOSAR_NATIVE_DEM_NVM
    if (Aosar_DemAgingLayoutId != (AOSAR_DEM_NVM_CONFIG)) {
        return FALSE;
    }
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
    const uint32 cycles = AOSAR_DEM_CYCLE_COUNT;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        const Aosar_DemAgingType *row = &Aosar_DemAgingDtcs[i];
        if ((row->Threshold == 0u) || (row->CycleIndex >= cycles) ||
            ((i > 0u) &&
             (row->DtcIndex <= Aosar_DemAgingDtcs[i - 1u].DtcIndex)) ||
            !Dem_ValidOwner(row->DtcIndex)) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    return TRUE;
}
#endif /* First writes, aging or FDC records */

#endif /* DEM_STATUSCONFIG_H */

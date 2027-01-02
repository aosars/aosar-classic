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
 * @file Dem_Config.h
 * @brief Shared event lookup and precompiled configuration checks.
 */

#ifndef DEM_CONFIG_H
#define DEM_CONFIG_H

#include "Dem_Cfg.h"
#include "Std_Types.h"
#ifdef AOSAR_NATIVE_DEM_NVM
#include "Aosar_DemNvM_Cfg.h"
/* A counter-only client must preserve the optional tails verbatim. */
#if defined(AOSAR_DEM_NVM_CYCLE_BASE) != \
    defined(AOSAR_DEM_NVM_CYCLE_STRIDE)
#error "Incomplete Dem nonvolatile cycle counters"
#elif defined(AOSAR_DEM_NVM_CYCLE_BASE)
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#error "Nonvolatile Dem cycle counters require ordered entries"
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#define DEM_CYCLE_BASE (AOSAR_DEM_NVM_CYCLE_BASE)
#define DEM_COUNT_BYTES \
    ((uint32)(AOSAR_DEM_NVM_ENTRY_COUNT) * (AOSAR_DEM_NVM_CYCLE_STRIDE))
_Static_assert((DEM_CYCLE_BASE >= 9u) && (DEM_CYCLE_BASE <= 24u) &&
                   ((AOSAR_DEM_NVM_STATE_VERSION) ==
                    (25u + ((DEM_CYCLE_BASE - 9u) % 2u))) &&
                   (((AOSAR_DEM_NVM_CYCLE_STRIDE) == 3u) ||
                    ((AOSAR_DEM_NVM_CYCLE_STRIDE) == 5u)),
               "Invalid Dem cycle counter layout");
#else
#define DEM_CYCLE_BASE  (AOSAR_DEM_NVM_STATE_VERSION)
#define DEM_COUNT_BYTES 0u
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

#ifdef AOSAR_DEM_NVM_FDC_BASE
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#error "Nonvolatile Dem FDC peaks require ordered entries"
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#define DEM_FDC_BASE  (AOSAR_DEM_NVM_FDC_BASE)
#define DEM_FDC_BYTES (2u * (uint32)(AOSAR_DEM_NVM_EVENTS))
_Static_assert((DEM_FDC_BASE >= 9u) && (DEM_FDC_BASE <= 22u) &&
                   (DEM_CYCLE_BASE ==
                    (23u + ((DEM_FDC_BASE - 9u) % 2u))),
               "Invalid Dem FDC storage version");
#else
#define DEM_FDC_BASE  DEM_CYCLE_BASE
#define DEM_FDC_BYTES 0u
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */

#if defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) != \
    defined(AOSAR_DEM_NVM_EXTERNAL_BASE)
#error "Incomplete Dem nonvolatile external data"
#elif defined(AOSAR_DEM_NVM_EXTERNAL_BYTES)
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#error "Nonvolatile Dem external data requires ordered entries"
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#define DEM_EXTERNAL_BASE  (AOSAR_DEM_NVM_EXTERNAL_BASE)
#define DEM_EXTERNAL_BYTES (AOSAR_DEM_NVM_EXTERNAL_BYTES)
_Static_assert((DEM_EXTERNAL_BYTES >= 3u) &&
                   ((uint64)DEM_EXTERNAL_BYTES <= 65535u) &&
                   (DEM_EXTERNAL_BASE >= 9u) && (DEM_EXTERNAL_BASE <= 20u) &&
                   (DEM_FDC_BASE == (21u + ((DEM_EXTERNAL_BASE - 9u) % 2u))),
               "Invalid Dem external data version");
#else
#define DEM_EXTERNAL_BASE  DEM_FDC_BASE
#define DEM_EXTERNAL_BYTES 0u
#endif /* External record tail */

#if defined(AOSAR_DEM_NVM_PRESTORE_BYTES) != \
    defined(AOSAR_DEM_NVM_PRESTORE_BASE)
#error "Incomplete Dem nonvolatile prestorage"
#elif defined(AOSAR_DEM_NVM_PRESTORE_BYTES)
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#error "Nonvolatile Dem prestorage requires ordered entries"
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#define DEM_PREFIX_VERSION (AOSAR_DEM_NVM_PRESTORE_BASE)
#define DEM_PRESTORE_BYTES (AOSAR_DEM_NVM_PRESTORE_BYTES)
_Static_assert((DEM_PRESTORE_BYTES >= 2u) &&
                   ((uint64)DEM_PRESTORE_BYTES <= 65535u) &&
                   (DEM_PREFIX_VERSION >= 9u) && (DEM_PREFIX_VERSION <= 18u) &&
                   (DEM_EXTERNAL_BASE ==
                    (19u + ((DEM_PREFIX_VERSION - 9u) % 2u))),
               "Invalid Dem prestorage version");
#else
#define DEM_PREFIX_VERSION DEM_EXTERNAL_BASE
#define DEM_PRESTORE_BYTES 0u
#endif /* Candidate tail */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
#define DEM_FRAME_BYTES (AOSAR_DEM_NVM_FREEZE_BYTES)
/* Counter clients only see the shared header, including its version. */
#if DEM_PREFIX_VERSION >= 17u
#define DEM_ORDERED_BASE 17u
#elif DEM_PREFIX_VERSION >= 15u
#define DEM_ORDERED_BASE 15u
#else
#define DEM_ORDERED_BASE ((DEM_PREFIX_VERSION >= 13u) ? 13u : 11u)
#endif /* Configured or calculated records */
#else
#define DEM_FRAME_BYTES  0u
#define DEM_ORDERED_BASE 9u
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#ifdef AOSAR_NATIVE_DEM_STATUS
#include "Dem_StatusConfig.h"
#elif defined(AOSAR_DEM_EVENT_AVAILABILITY) || \
    defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT)
#error "Runtime event availability requires native status"
#elif defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) || \
    defined(AOSAR_DEM_ENABLE_INITIAL_MASK)
#error "Dem enable conditions require native status"
#elif defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) || \
    defined(AOSAR_DEM_STORAGE_INITIAL_MASK)
#error "Dem storage conditions require native status"
#elif defined(AOSAR_DEM_INIT_MONITOR_COUNT)
#error "Dem monitor initialization requires native status"
#elif defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) || \
    defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) || \
    defined(AOSAR_DEM_GENERAL_INTERFACE_SUPPORT)
#error "Dem monitor notifications require native status"
#elif defined(AOSAR_DEM_GENERAL_UDS_CHANGE) || \
    defined(AOSAR_DEM_UDS_CHANGE_COUNT)
#error "Dem event UDS notifications require native status"
#elif defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) || \
    defined(AOSAR_DEM_FREEZE_MONITOR_COUNT)
#error "Dem monitor readers require native status"
#elif defined(AOSAR_DEM_MONITOR_DATA_COUNT) || \
    defined(AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN)
#error "Dem monitor data require native status"
#elif defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) || \
    defined(AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN)
#error "Dem associated IDs require native status"
#elif defined(AOSAR_DEM_AGING_FIRST_ACTIVE)
#error "Dem first active aging requires native status"
#elif defined(AOSAR_DEM_SIGNIFICANCE)
#error "Dem significance requires native status"
#elif defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS)
#error "Dem unmapped event clearing requires native status"
#elif defined(AOSAR_DEM_DATA_CHANGE_COUNT) || \
    defined(AOSAR_DEM_GENERAL_DATA_CHANGE)
#error "Dem data notifications require native status"
#elif defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT)
#error "Dem clear permissions require native status"
#elif defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    defined(AOSAR_DEM_CLEAR_START_COUNT)
#error "Dem clear notifications require native status"
#elif defined(AOSAR_DEM_DTC_CHANGE_COUNT)
#error "Dem DTC notifications require native status"
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

/* Derive ownership here only. Any definition, even STD_OFF, would let
 * a counter client reset the application's remaining state. */
#ifdef DEM_OWNS_BLOCK
#error "DEM_OWNS_BLOCK is internal to Dem"
#endif /* defined(DEM_OWNS_BLOCK) */

/* Return the table size on a miss. A valid key may itself be 65535. */
static inline uint32 Dem_FindEvent(uint32 id)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_EVENT_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const Aosar_DemEventConfigType *event = &Aosar_DemEvents[mid];
        if (event->EventId == id) {
            return mid;
        }
        if (event->EventId < id) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return AOSAR_DEM_EVENT_COUNT;
}

/* A class belongs to one algorithm. Check its index before reading it.
 * Monitor-internal debouncing cannot accept PREFAILED or PREPASSED
 * (SWS_Dem_01408, ECUC_Dem_00883, ECUC_Dem_00891). */
static inline boolean Dem_ValidDebounce(const Aosar_DemEventConfigType *event)
{
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if ((event->Algorithm == AOSAR_DEM_COUNTER_BASED) &&
        (event->ClassIndex < (AOSAR_DEM_COUNTER_CLASS_COUNT))) {
        const Aosar_DemCounterClassType *counter =
            &Aosar_DemCounterClasses[event->ClassIndex];
#ifdef AOSAR_NATIVE_DEM
#if defined(AOSAR_NATIVE_DEM_NVM) && ((AOSAR_DEM_NVM_COUNT) == 0u)
        /* A state-only block cannot satisfy a storage request. */
        if (counter->Storage) {
            return FALSE;
        }
#endif /* Shared block without counter slots */
        /* ECUC_Dem_00638 and ECUC_Dem_00639 allow all signed 16-bit
         * targets. The generated table uses zero for an absent target. */
        if ((!counter->JumpUp && (counter->JumpUpValue != 0)) ||
            (!counter->JumpDown && (counter->JumpDownValue != 0))) {
            return FALSE;
        }
#endif /* defined(AOSAR_NATIVE_DEM) */
        return (counter->FailedThreshold > 0) &&
               (counter->PassedThreshold < 0) &&
               (counter->IncrementStepSize > 0u) &&
               (counter->IncrementStepSize <= 32767u) &&
               (counter->DecrementStepSize > 0u) &&
               (counter->DecrementStepSize <= 32768u) &&
               ((counter->Behavior == AOSAR_DEM_FREEZE) ||
                (counter->Behavior == AOSAR_DEM_RESET));
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if ((event->Algorithm == AOSAR_DEM_TIME_BASED) &&
        (event->ClassIndex < (AOSAR_DEM_TIME_CLASS_COUNT))) {
        const Aosar_DemTimeClassType *timeClass =
            &Aosar_DemTimeClasses[event->ClassIndex];
        return (timeClass->FailedThresholdUs >= 1000u) &&
               (timeClass->FailedThresholdUs <= 3600000000u) &&
               (timeClass->PassedThresholdUs >= 1000u) &&
               (timeClass->PassedThresholdUs <= 3600000000u) &&
               ((timeClass->Behavior == AOSAR_DEM_FREEZE) ||
                (timeClass->Behavior == AOSAR_DEM_RESET));
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u) && \
    ((AOSAR_DEM_TIME_CLASS_COUNT) == 0u)
    (void)event;
#endif /* Both Dem class counts are zero */
    return FALSE;
}

#ifdef AOSAR_NATIVE_DEM
#ifndef AOSAR_DEM_MAIN_PERIOD_US
/** @brief Default serialized host period in microseconds. */
#define AOSAR_DEM_MAIN_PERIOD_US 1000u
#endif /* !defined(AOSAR_DEM_MAIN_PERIOD_US) */

_Static_assert(((AOSAR_DEM_MAIN_PERIOD_US) > 0) &&
                   ((uint64)(AOSAR_DEM_MAIN_PERIOD_US) <= 100000u),
               "Invalid Dem main period");
_Static_assert((AOSAR_DEM_NO_CLASS) == 65535u, "Invalid Dem class sentinel");
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
_Static_assert(((AOSAR_DEM_MONITOR_FDC_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_MONITOR_FDC_COUNT) <=
                    (AOSAR_DEM_EVENT_COUNT)),
               "Invalid Dem monitor FDC count");
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */

#ifdef AOSAR_NATIVE_DEM_NVM
_Static_assert(((AOSAR_DEM_NVM_ID) >= 2) &&
                   ((uint64)(AOSAR_DEM_NVM_ID) <= 65535u) &&
                   ((uint64)(AOSAR_DEM_NVM_CONFIG) <= 0xffffffffu) &&
                   ((AOSAR_DEM_NVM_RECORD) > 0) &&
                   ((AOSAR_DEM_NVM_RECORD) <= (AOSAR_DEM_NVM_BYTES)) &&
                   ((uint64)(AOSAR_DEM_NVM_BYTES) <= 65535u),
               "Invalid Dem NvM block");
#if (AOSAR_DEM_NVM_COUNT) > 0u
#define DEM_HAS_COUNTER_SLOTS
_Static_assert(((uint64)(AOSAR_DEM_NVM_COUNT) <= (AOSAR_DEM_EVENT_COUNT)) &&
                   ((AOSAR_DEM_NVM_COUNT) == (sizeof(Aosar_DemNvMSlots) /
                                              sizeof(Aosar_DemNvMSlots[0]))) &&
                   ((AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u),
               "Invalid Dem slot count");
#else
_Static_assert((AOSAR_DEM_NVM_COUNT) == 0u, "Invalid Dem slot count");
#endif /* (AOSAR_DEM_NVM_COUNT) > 0u */

#if defined(DEM_HAS_COUNTER_SLOTS) || defined(AOSAR_NATIVE_DEM_STATUS)
#define DEM_HAS_STORAGE
#if !defined(AOSAR_DEM_NVM_STATE_VERSION) || defined(AOSAR_NATIVE_DEM_STATUS)
#define DEM_OWNS_BLOCK
#endif /* Counter-only image or native status owner */
#endif /* Dem owns counters or status in this block */

#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
#error "Stored Dem freeze frames require ordered entries"
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
_Static_assert(((AOSAR_DEM_NVM_FREEZE_BYTES) >= 2u) &&
                   ((uint64)(AOSAR_DEM_NVM_FREEZE_BYTES) <= 65535u),
               "Invalid Dem freeze frame storage");
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#if !defined(AOSAR_DEM_NVM_STATE_VERSION) || \
    defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT)
#error "Ordered Dem entries require a version without separate flags"
#endif /* Missing version macro or unexpected flag bytes */
_Static_assert(((DEM_PREFIX_VERSION == DEM_ORDERED_BASE) ||
                (DEM_PREFIX_VERSION == (DEM_ORDERED_BASE + 1u))) &&
                   ((AOSAR_DEM_NVM_ENTRY_COUNT) > 0) &&
                   ((uint64)(AOSAR_DEM_NVM_ENTRY_COUNT) <= (31u * 255u)),
               "Invalid Dem entry storage");
/* Even opaque state needs one origin and its declared slots. */
#define DEM_MIN_ENTRY_BYTES \
    (2UL + DEM_FRAME_BYTES + DEM_PRESTORE_BYTES + DEM_EXTERNAL_BYTES + \
     DEM_FDC_BYTES + DEM_COUNT_BYTES + \
     (((DEM_PREFIX_VERSION == DEM_ORDERED_BASE) ? 2UL : 3UL) * \
      (AOSAR_DEM_NVM_ENTRY_COUNT)))
#elif defined(AOSAR_DEM_NVM_STATE_VERSION)
_Static_assert(((AOSAR_DEM_NVM_STATE_VERSION) >= 2) &&
                   ((AOSAR_DEM_NVM_STATE_VERSION) <= 8),
               "Invalid shared Dem image");
#define DEM_MIN_ENTRY_BYTES 0UL
#endif /* AOSAR_DEM_NVM_ENTRY_COUNT or AOSAR_DEM_NVM_STATE_VERSION */
#ifdef AOSAR_DEM_NVM_STATE_VERSION
/* State owners validate the exact size including optional sections. */
_Static_assert(((uint64)(AOSAR_DEM_NVM_CYCLES) <= 65535u) &&
                   ((AOSAR_DEM_NVM_EVENTS) == (AOSAR_DEM_EVENT_COUNT)) &&
                   ((AOSAR_DEM_NVM_RECORD) >=
                    (18UL + (4UL * (AOSAR_DEM_NVM_COUNT)) +
                     (2UL * (AOSAR_DEM_NVM_CYCLES)) +
                     (5UL * (AOSAR_DEM_NVM_EVENTS)) + DEM_MIN_ENTRY_BYTES)),
               "Invalid shared Dem image");
#else
_Static_assert(((AOSAR_DEM_NVM_COUNT) > 0u) &&
                   ((AOSAR_DEM_NVM_RECORD) ==
                    (14UL + (4UL * (AOSAR_DEM_NVM_COUNT)))),
               "Invalid Dem counter record");
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */

#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
/* SWS_Dem_00676 applies even to a storage request awaiting a block. */
static inline boolean Dem_IsStored(const Aosar_DemEventConfigType *event)
{
    return (event->Algorithm == AOSAR_DEM_COUNTER_BASED) &&
           Aosar_DemCounterClasses[event->ClassIndex].Storage;
}
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */

/* Keep excluded IDs out of active event, debounce and storage rows.
 * Only the availability query distinguishes them from unknown IDs. */
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
_Static_assert(((AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) <=
                    (65535u - (AOSAR_DEM_EVENT_COUNT))) &&
                   ((sizeof(Aosar_DemUnavailableEvents) /
                     sizeof(Aosar_DemUnavailableEvents[0])) ==
                    (AOSAR_DEM_UNAVAILABLE_EVENT_COUNT)),
               "Invalid Dem unavailable event count");

static inline boolean Dem_ContainsKey(const uint16 *keys, uint32 count,
                                      uint32 key)
{
    uint32 low = 0u;
    uint32 high = count;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (keys[mid] < key) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return (low < count) && (keys[low] == key);
}
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */

static inline boolean Dem_UnavailableEvent(uint32 id)
{
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
    return Dem_ContainsKey(Aosar_DemUnavailableEvents,
                           AOSAR_DEM_UNAVAILABLE_EVENT_COUNT, id);
#else
    (void)id;
    return FALSE;
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */
}

#ifdef AOSAR_DEM_UNAVAILABLE_DTC_COUNT
#if !defined(AOSAR_NATIVE_DEM_DTC) || !defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT)
#error "Unavailable Dem DTCs require DTCs and unavailable events"
#else
_Static_assert(((AOSAR_DEM_UNAVAILABLE_DTC_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) <=
                    (AOSAR_DEM_UNAVAILABLE_EVENT_COUNT)) &&
                   ((uint64)(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) <=
                    (AOSAR_DEM_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemUnavailableDtcs) ==
                    (AOSAR_DEM_UNAVAILABLE_DTC_COUNT)),
               "Invalid Dem unavailable DTC count");
static inline boolean Dem_UnavailableDtc(uint32 dtc)
{
    return Dem_ContainsKey(Aosar_DemUnavailableDtcs,
                           AOSAR_DEM_UNAVAILABLE_DTC_COUNT, dtc);
}
#endif /* Availability prerequisites */
#endif /* defined(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) */

#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
/* Active rows and links have already been validated. A combined DTC
 * stays visible while at least one member remains available. */
static inline boolean Dem_ValidAvailability(void)
{
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_UNAVAILABLE_EVENT_COUNT); ++i) {
        const uint32 id = Aosar_DemUnavailableEvents[i];
        if ((id <= previous) || (Dem_FindEvent(id) < (AOSAR_DEM_EVENT_COUNT))) {
            return FALSE;
        }
        previous = id;
    }
#ifdef AOSAR_DEM_UNAVAILABLE_DTC_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_UNAVAILABLE_DTC_COUNT); ++i) {
        const uint32 dtc = Aosar_DemUnavailableDtcs[i];
        if ((dtc >= (AOSAR_DEM_DTC_COUNT)) ||
            ((i != 0u) && (dtc <= Aosar_DemUnavailableDtcs[i - 1u]))) {
            return FALSE;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        if (Dem_UnavailableDtc(Aosar_DemEventDtcs[i].DtcIndex)) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) */
    return TRUE;
}
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */

/* Slots follow the stored subset in event order. Validate each class
 * before using it to decide whether a slot is required. */
static inline boolean Dem_ValidConfig(void)
{
#ifdef DEM_HAS_COUNTER_SLOTS
    uint32 slot = 0u;
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
    uint32 readers = 0u;
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
#if defined(AOSAR_NATIVE_DEM_NVM) && defined(AOSAR_DEM_NVM_STATE_VERSION)
    if (Aosar_DemNvMLayoutId != (AOSAR_DEM_NVM_CONFIG)) {
        return FALSE;
    }
#endif /* Native Dem with shared state */
#ifdef AOSAR_NATIVE_DEM_STATUS
    if (!Dem_ValidCycles()) {
        return FALSE;
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    if (!Dem_ValidDtcs()) {
        return FALSE;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    uint16 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const Aosar_DemEventConfigType *event = &Aosar_DemEvents[i];
        if ((event->EventId <= previous) ||
            ((event->EventKind != AOSAR_DEM_KIND_BSW) &&
             (event->EventKind != AOSAR_DEM_KIND_SWC)) ||
            ((event->ReportingType != AOSAR_DEM_STANDARD_REPORTING) &&
             (event->ReportingType != AOSAR_DEM_WITH_MONITOR_DATA))) {
            return FALSE;
        }
        previous = event->EventId;
        if (event->Algorithm == AOSAR_DEM_MONITOR_INTERNAL) {
            if (event->ClassIndex != (AOSAR_DEM_NO_CLASS)) {
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
                /* One callback per participating event in event ID order. */
                if (event->ClassIndex != readers) {
                    return FALSE;
                }
                ++readers;
#else
                return FALSE;
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
            }
        } else {
            if (!Dem_ValidDebounce(event)) {
                return FALSE;
            }
#ifdef DEM_HAS_COUNTER_SLOTS
            if (Dem_IsStored(event)) {
                if ((slot >= (AOSAR_DEM_NVM_COUNT)) ||
                    (Aosar_DemNvMSlots[slot].EventId != event->EventId) ||
                    (Aosar_DemNvMSlots[slot].EventIndex != i)) {
                    return FALSE;
                }
                ++slot;
            }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
        }
    }
#ifdef AOSAR_DEM_UNAVAILABLE_EVENT_COUNT
    if (!Dem_ValidAvailability()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_UNAVAILABLE_EVENT_COUNT) */
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
    if (readers != (AOSAR_DEM_MONITOR_FDC_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
#ifdef DEM_HAS_COUNTER_SLOTS
    if (slot != (AOSAR_DEM_NVM_COUNT)) {
        return FALSE;
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#if defined(AOSAR_NATIVE_DEM_STATUS) && \
    (defined(AOSAR_DEM_COUNTER_FDC) || defined(AOSAR_DEM_TIME_FDC))
    if (!Dem_ValidFdc()) {
        return FALSE;
    }
#endif /* Native status with FDC thresholds */
#if defined(DEM_HAS_IMMEDIATE) || defined(AOSAR_DEM_DTC_AGING_COUNT) || \
    defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
    return Dem_ValidTriggers();
#else
    return TRUE;
#endif /* First writes or aging */
}
#endif /* defined(AOSAR_NATIVE_DEM) */

#endif /* DEM_CONFIG_H */

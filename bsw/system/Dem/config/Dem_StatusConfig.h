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
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef AOSAR_NATIVE_DEM_NVM
#include "Aosar_DemNvM_Cfg.h"
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

/* Fixed configuration arrays only. Neither sizeof evaluates its operand. */
#define DEM_TABLE_LENGTH(table) (sizeof(table) / sizeof((table)[0]))

_Static_assert(
    ((AOSAR_DEM_CYCLE_COUNT) > 0u) &&
        ((uint64)(AOSAR_DEM_CYCLE_COUNT) <= 256u) &&
        (DEM_TABLE_LENGTH(Aosar_DemCycles) == (AOSAR_DEM_CYCLE_COUNT)) &&
        (DEM_TABLE_LENGTH(Aosar_DemEventCycles) == (AOSAR_DEM_EVENT_COUNT)),
    "Invalid Dem cycle count");

#ifdef AOSAR_NATIVE_DEM_DTC
_Static_assert(
    ((AOSAR_DEM_CYCLE_HAS_DTCS) == STD_ON) &&
        ((AOSAR_DEM_DTC_TRANSLATION) == 1u) &&
        (((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON) ||
         ((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF)) &&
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

#ifdef AOSAR_NATIVE_DEM_NVM
/* The status owner understands the entire record or rejects the layout.
 * A counter-only owner can still preserve later versions opaquely. */
#define DEM_STATE_BYTES \
    (18UL + (4UL * (AOSAR_DEM_NVM_COUNT)) + (2UL * (AOSAR_DEM_CYCLE_COUNT)) + \
     (5UL * (AOSAR_DEM_EVENT_COUNT)))
_Static_assert(((AOSAR_DEM_CYCLE_NVM_CONFIG) == (AOSAR_DEM_NVM_CONFIG)) &&
                   ((AOSAR_DEM_NVM_CYCLES) == (AOSAR_DEM_CYCLE_COUNT)),
               "Invalid Dem cycle storage");
#if (AOSAR_DEM_NVM_STATE_VERSION) == 3u
#define DEM_HAS_IMMEDIATE
_Static_assert(((AOSAR_DEM_NVM_STATE_VERSION) == 3u) &&
                   ((AOSAR_DEM_NVM_IMMEDIATE_COUNT) ==
                    (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) &&
                   ((AOSAR_DEM_DTC_IMMEDIATE_COUNT) > 0u) &&
                   ((uint64)(AOSAR_DEM_DTC_IMMEDIATE_COUNT) <=
                    (AOSAR_DEM_EVENT_DTC_COUNT)) &&
                   (DEM_TABLE_LENGTH(Aosar_DemImmediateDtcs) ==
                    (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) &&
                   ((AOSAR_DEM_NVM_RECORD) ==
                    (DEM_STATE_BYTES + (AOSAR_DEM_DTC_IMMEDIATE_COUNT))),
               "Invalid immediate Dem storage");
#else
_Static_assert(((AOSAR_DEM_NVM_STATE_VERSION) == 2u) &&
                   ((AOSAR_DEM_NVM_RECORD) == DEM_STATE_BYTES),
               "Invalid Dem status storage");
#endif /* (AOSAR_DEM_NVM_STATE_VERSION) == 3u */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#if !defined(DEM_HAS_IMMEDIATE) && (defined(AOSAR_DEM_DTC_IMMEDIATE_COUNT) || \
                                    defined(AOSAR_DEM_NVM_IMMEDIATE_COUNT))
#error "Immediate Dem storage requires a version 3 block"
#endif /* Immediate settings outside the version 3 profile */

/* Use a widened bound so cycle 255 remains valid with 256 cycles. */
static inline boolean Dem_ValidCycles(void)
{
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
        if ((rule->EventId != Aosar_DemEvents[i].EventId) ||
            (rule->CycleIndex >= count) ||
            (rule->ConfirmationThreshold == 0u)) {
            return FALSE;
        }
    }
    return TRUE;
}

#ifdef AOSAR_NATIVE_DEM_DTC
/* Only use checked DTC and attribute indices. */
static inline uint32 Dem_MemoryOf(uint32 dtc)
{
    return Aosar_DemDtcAttributes[Aosar_DemDtcs[dtc].AttributesIndex]
        .MemoryIndex;
}

/* Check memory-scoped order, then event order and optional uniqueness.
 * At most 256 bytes of temporary bits, even with 65535 DTCs. */
static inline boolean Dem_ValidDtcs(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        const Aosar_DemMemoryType *m = &Aosar_DemMemories[i];
        if ((m->Capacity == 0u) || (m->UserDefined != (i != 0u)) ||
            ((i == 0u) && (m->Identifier != 0u)) ||
            ((i > 1u) &&
             (m->Identifier <= Aosar_DemMemories[i - 1u].Identifier)) ||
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
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if ((link->EventId <= previous) ||
            (link->EventIndex >= (AOSAR_DEM_EVENT_COUNT)) ||
            (link->EventId != Aosar_DemEvents[link->EventIndex].EventId) ||
            (link->DtcIndex >= (AOSAR_DEM_DTC_COUNT))) {
            return FALSE;
        }
        previous = link->EventId;
    }
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF
    _Static_assert((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF,
                   "Inconsistent Dem combination switch");
    for (uint32 base = 0u; base < (AOSAR_DEM_DTC_COUNT); base += 2048u) {
        uint8 seen[256] = { 0u };
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const uint32 dtc = Aosar_DemEventDtcs[i].DtcIndex;
            if ((dtc >= base) && (dtc < (base + 2048u))) {
                const uint32 byte = (dtc - base) / 8u;
                const uint8 bit = (uint8)(1u << (dtc % 8u));
                if ((seen[byte] & bit) != 0u) {
                    return FALSE;
                }
                seen[byte] |= bit;
            }
        }
    }
#else
    _Static_assert((AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON,
                   "Inconsistent Dem combination switch");
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_OFF */
    return TRUE;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#if defined(AOSAR_DEM_COUNTER_FDC) || defined(AOSAR_DEM_TIME_FDC)
/* SWS_Dem_CONSTR_06151 and SWS_Dem_CONSTR_06155. A shared class needs
 * only one FDC owner. The host has no freeze-frame or extended-data
 * triggers. Each index uses bit 0 for counters and bit 1 for timers.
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
                (Aosar_DemMemories[Dem_MemoryOf(link->DtcIndex)].Trigger ==
                 AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD)) {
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

/* Immediate FDC storage also requires a threshold for each member.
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

static inline boolean Dem_ValidImmediate(void)
{
    if (Aosar_DemDtcLayoutId != (AOSAR_DEM_NVM_CONFIG)) {
        return FALSE;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        const uint32 dtc = Aosar_DemImmediateDtcs[i];
        if ((dtc >= (AOSAR_DEM_DTC_COUNT)) ||
            ((i > 0u) && (dtc <= Aosar_DemImmediateDtcs[i - 1u]))) {
            return FALSE;
        }
        const boolean fdc = Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger ==
                            AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD;
        boolean found = FALSE;
        for (uint32 j = 0u; j < (AOSAR_DEM_EVENT_DTC_COUNT); ++j) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[j];
            if (link->DtcIndex == dtc) {
                found = TRUE;
                if (fdc && !Dem_HasTrigger(link->EventIndex)) {
                    return FALSE;
                }
            }
        }
        if (!found) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* defined(DEM_HAS_IMMEDIATE) */

#endif /* DEM_STATUSCONFIG_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_dem.c
 * @brief Validate resolved Com events without calling the Dem service.
 */

#include "check_dem.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "Dem_Cfg.h"
#include "Std_Types.h"

#include <stdio.h>

#if (((COM_RX_TIMEOUT_DEM) == STD_ON) || ((COM_TX_TIMEOUT_DEM) == STD_ON)) && \
    (!defined(COM_TIMEOUT_EVENT_COUNT) || ((COM_TIMEOUT_EVENT_COUNT) > 0u))
/* A class belongs to one algorithm. Check its index before reading it.
 * Monitor-internal debouncing cannot accept PREFAILED or PREPASSED
 * (SWS_Dem_01408, ECUC_Dem_00883, ECUC_Dem_00891). */
static boolean valid_debounce(const Aosar_DemEventConfigType *event)
{
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if ((event->Algorithm == AOSAR_DEM_COUNTER_BASED) &&
        (event->ClassIndex < (AOSAR_DEM_COUNTER_CLASS_COUNT))) {
        const Aosar_DemCounterClassType *counter =
            &Aosar_DemCounterClasses[event->ClassIndex];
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

/* ECUC_Com_10047. The adapter also contains unrelated events, so check
 * the reporting contract only for IDs available to Com. */
static boolean valid_reference(uint32 id)
{
    if (id == 0u) {
        return TRUE;
    }
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_EVENT_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const Aosar_DemEventConfigType *event = &Aosar_DemEvents[mid];
        if (event->EventId == id) {
            /* SWS_Com_00670, SWS_Dem_00183. No monitor data is passed. */
            if ((event->EventKind == AOSAR_DEM_KIND_BSW) &&
                (event->ReportingType == AOSAR_DEM_STANDARD_REPORTING) &&
                valid_debounce(event)) {
                return TRUE;
            }
            break;
        }
        if (event->EventId < id) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    (void)fprintf(stderr, "Missing or ineligible Com timeout event %lu\n",
                  (unsigned long)id);
    return FALSE;
}
#endif /* Com reporting with a nonempty or omitted event list */

boolean Aosar_CheckComDem(void)
{
    uint32 previous = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const uint32 id = Aosar_DemEvents[i].EventId;
        if (id <= previous) {
            (void)fprintf(stderr, "Invalid Dem event ID %lu\n",
                          (unsigned long)id);
            return FALSE;
        }
        previous = id;
    }
#ifdef COM_TIMEOUT_EVENT_COUNT
#if (COM_TIMEOUT_EVENT_COUNT) > 0u
    for (uint32 i = 0u; i < (COM_TIMEOUT_EVENT_COUNT); ++i) {
        if (!valid_reference(Com_TimeoutEventIds[i])) {
            return FALSE;
        }
    }
#endif /* (COM_TIMEOUT_EVENT_COUNT) > 0u */
#else
    /* Numeric-only Com configurations have no list to cross-check. */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
    for (uint32 i = 0u; i < (COM_RX_SIGNAL_COUNT); ++i) {
        if (!valid_reference(Com_RxPolicies[i].TimeoutEvent)) {
            return FALSE;
        }
    }
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */
#if (COM_TX_TIMEOUT_DEM) == STD_ON
    for (uint32 i = 0u; i < (COM_TX_SIGNAL_COUNT); ++i) {
        if (!valid_reference(Com_TxSignalConfigs[i].TimeoutEvent)) {
            return FALSE;
        }
    }
#endif /* (COM_TX_TIMEOUT_DEM) == STD_ON */
#endif /* defined(COM_TIMEOUT_EVENT_COUNT) */
    return TRUE;
}

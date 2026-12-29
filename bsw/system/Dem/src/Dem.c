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
 * @file Dem.c
 * @brief Keep event qualification independent of shared parameter classes.
 */

#include "Dem.h"
#include "Dem_Cfg.h"
#include "Dem_Config.h"
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#ifdef DEM_HAS_COUNTER_SLOTS
#include "Dem_Storage.h"
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#if (DEM_DEV_ERROR_DETECT) == STD_ON
#include "Det.h"
#endif /* (DEM_DEV_ERROR_DETECT) == STD_ON */

#if (DEM_AR_RELEASE_MAJOR_VERSION != 4u) || \
    (DEM_AR_RELEASE_MINOR_VERSION != 12u) || \
    (DEM_AR_RELEASE_REVISION_VERSION != 0u) || (DEM_SW_MAJOR_VERSION != 0u) || \
    (DEM_SW_MINOR_VERSION != 0u) || (DEM_SW_PATCH_VERSION != 0u)
#error "Inconsistent Dem version"
#endif /* Dem header and source versions */

typedef enum
{
    DEM_COLD,       /**< No reports accepted. */
    DEM_EARLY,      /**< Only volatile reports are available. */
    DEM_ACTIVE,     /**< All configured services are ready. */
    DEM_RETRY_WRITE /**< Stored counters frozen for a shutdown retry. */
} Dem_PhaseType;

#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
typedef struct
{
    uint32 Elapsed;  /**< Microseconds, capped at the selected threshold. */
    boolean Failing; /**< TRUE for the failed direction. */
    boolean Running; /**< FALSE while reset, frozen or qualified. */
} Dem_TimerType;
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

/* One serial owner. PreInit clears every event before enabling reports.
 * Each class has its own parameter domain, never a shared runtime value. */
static Dem_PhaseType Dem_Phase;
static Dem_MonitorStatusType Dem_Status[AOSAR_DEM_EVENT_COUNT];
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
static sint16 Dem_Counters[AOSAR_DEM_EVENT_COUNT];
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
static Dem_TimerType Dem_Timers[AOSAR_DEM_EVENT_COUNT];
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

/* MISRA C:2025 R17.11 deviation. Det_ReportError stops with DET on. */
static void Dem_Error(uint8 api, uint8 error)
{
#if (DEM_DEV_ERROR_DETECT) == STD_ON
    (void)Det_ReportError(DEM_MODULE_ID, 0u, api, error);
#else
    (void)api;
    (void)error;
#endif /* (DEM_DEV_ERROR_DETECT) == STD_ON */
}

static void Dem_ClearProgress(uint32 index)
{
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    Dem_Counters[index] = 0;
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    Dem_Timers[index].Elapsed = 0u;
    Dem_Timers[index].Running = FALSE;
    Dem_Timers[index].Failing = FALSE;
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u) && \
    ((AOSAR_DEM_TIME_CLASS_COUNT) == 0u)
    (void)index;
#endif /* Both Dem class counts are zero */
}

void Dem_PreInit(void)
{
    if ((Dem_Phase == DEM_RETRY_WRITE) || (Dem_Phase == DEM_ACTIVE)) {
        Dem_Error(0x01u, DEM_E_WRONG_CONDITION);
    } else if (!Dem_ValidConfig()) {
        Dem_Error(0x01u, DEM_E_INIT_FAILED);
    } else {
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
            Dem_ClearProgress(i);
            Dem_Status[i] = DEM_MONITOR_STATUS_TNCTOC;
        }
        Dem_Phase = DEM_EARLY;
    }
}

void Dem_Init(const Dem_ConfigType *ConfigPtr)
{
    if ((ConfigPtr != NULL_PTR) || (Dem_Phase != DEM_EARLY)) {
        Dem_Error(0x02u, DEM_E_INIT_FAILED);
        return;
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    if (!Dem_RestoreCounters(Dem_Counters)) {
        Dem_Error(0x02u, DEM_E_INIT_FAILED);
        return;
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
    Dem_Phase = DEM_ACTIVE;
}

void Dem_Shutdown(void)
{
    if ((Dem_Phase != DEM_ACTIVE) && (Dem_Phase != DEM_RETRY_WRITE)) {
        Dem_Error(0x03u, DEM_E_UNINIT);
        return;
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    Dem_Phase = DEM_RETRY_WRITE;
    if (!Dem_SaveCounters(Dem_Counters)) {
        return;
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
    Dem_Phase = DEM_EARLY;
}

/* SWS_Dem_00676. Only volatile monitors may report during startup and
 * shutdown. Never expose stale monitor status through a read service. */
static uint32 Dem_Lookup(uint8 api, Dem_EventIdType id, boolean update)
{
    if ((Dem_Phase == DEM_COLD) || (!update && (Dem_Phase != DEM_ACTIVE))) {
        Dem_Error(api, DEM_E_UNINIT);
        return AOSAR_DEM_EVENT_COUNT;
    }
    const uint32 index = Dem_FindEvent(id);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        Dem_Error(api, DEM_E_PARAM_DATA);
    }
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    else if ((Dem_Phase != DEM_ACTIVE) &&
             Dem_IsStored(&Aosar_DemEvents[index])) {
        Dem_Error(api, DEM_E_WRONG_CONDITION);
        return AOSAR_DEM_EVENT_COUNT;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
    return index;
}

#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
/* Jump before stepping. The widened value also covers a decrement of
 * 32768 at the minimum signed counter (SWS_Dem_00419). */
static void Dem_Step(uint32 index, const Aosar_DemCounterClassType *cfg,
                     Dem_EventStatusType report)
{
    sint32 value = Dem_Counters[index];
    if (report == DEM_EVENT_STATUS_PREFAILED) {
        if (cfg->JumpUp && (value < cfg->JumpUpValue)) {
            value = cfg->JumpUpValue;
        }
        value += (sint32)cfg->IncrementStepSize;
    } else if (report == DEM_EVENT_STATUS_PREPASSED) {
        if (cfg->JumpDown && (value > cfg->JumpDownValue)) {
            value = cfg->JumpDownValue;
        }
        value -= (sint32)cfg->DecrementStepSize;
    } else {
        value = (report == DEM_EVENT_STATUS_FAILED) ? cfg->FailedThreshold
                                                    : cfg->PassedThreshold;
    }
    if (value >= cfg->FailedThreshold) {
        value = cfg->FailedThreshold;
        Dem_Status[index] = DEM_MONITOR_STATUS_TF;
    } else if (value <= cfg->PassedThreshold) {
        value = cfg->PassedThreshold;
        Dem_Status[index] = 0u;
    } else {
        /* The last qualified result remains visible. */
    }
    Dem_Counters[index] = (sint16)value;
}
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */

#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
static uint32 Dem_Limit(uint32 index)
{
    const Aosar_DemTimeClassType *cfg =
        &Aosar_DemTimeClasses[Aosar_DemEvents[index].ClassIndex];
    return Dem_Timers[index].Failing ? cfg->FailedThresholdUs
                                     : cfg->PassedThresholdUs;
}

/* SWS_Dem_00429, SWS_Dem_00433. Resume frozen progress without
 * restarting a running or already qualified timer. */
static void Dem_Arm(uint32 index, Dem_EventStatusType report)
{
    Dem_TimerType *timer = &Dem_Timers[index];
    const boolean failing = (report == DEM_EVENT_STATUS_PREFAILED) ||
                            (report == DEM_EVENT_STATUS_FAILED);
    if (timer->Failing != failing) {
        timer->Failing = failing;
        timer->Elapsed = 0u;
    }
    const uint32 limit = Dem_Limit(index);
    if ((report == DEM_EVENT_STATUS_FAILED) ||
        (report == DEM_EVENT_STATUS_PASSED)) {
        timer->Elapsed = limit;
        Dem_Status[index] = failing ? DEM_MONITOR_STATUS_TF : 0u;
    }
    timer->Running = timer->Elapsed < limit;
}
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    const uint32 index = Dem_Lookup(0x04u, EventId, TRUE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    const Aosar_DemEventConfigType *event = &Aosar_DemEvents[index];
    if (EventStatus > DEM_EVENT_STATUS_PREFAILED) {
        Dem_Error(0x04u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    if ((event->ReportingType != AOSAR_DEM_STANDARD_REPORTING) ||
        ((event->Algorithm == AOSAR_DEM_MONITOR_INTERNAL) &&
         (EventStatus > DEM_EVENT_STATUS_FAILED))) {
        Dem_Error(0x04u, DEM_E_WRONG_CONFIGURATION);
        return E_NOT_OK;
    }
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if (event->Algorithm == AOSAR_DEM_COUNTER_BASED) {
        Dem_Step(index, &Aosar_DemCounterClasses[event->ClassIndex],
                 EventStatus);
        return E_OK;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (event->Algorithm == AOSAR_DEM_TIME_BASED) {
        Dem_Arm(index, EventStatus);
        return E_OK;
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
    /* The validated table leaves only monitor-internal reports. */
    Dem_Status[index] =
        (EventStatus == DEM_EVENT_STATUS_FAILED) ? DEM_MONITOR_STATUS_TF : 0u;
    return E_OK;
}

void Dem_MainFunction(void)
{
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (Dem_Phase != DEM_COLD) {
        const uint32 period = AOSAR_DEM_MAIN_PERIOD_US;
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
            Dem_TimerType *timer = &Dem_Timers[i];
            if (timer->Running) {
                const uint32 limit = Dem_Limit(i);
                if ((limit - timer->Elapsed) <= period) {
                    timer->Elapsed = limit;
                    timer->Running = FALSE;
                    Dem_Status[i] = timer->Failing ? DEM_MONITOR_STATUS_TF : 0u;
                } else {
                    timer->Elapsed += period;
                }
            }
        }
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
}

Std_ReturnType
Dem_ResetEventDebounceStatus(Dem_EventIdType EventId,
                             Dem_DebounceResetStatusType DebounceResetStatus)
{
    const uint32 index = Dem_Lookup(0x09u, EventId, TRUE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (DebounceResetStatus == DEM_DEBOUNCE_STATUS_RESET) {
        Dem_ClearProgress(index);
    } else if (DebounceResetStatus == DEM_DEBOUNCE_STATUS_FREEZE) {
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
        Dem_Timers[index].Running = FALSE;
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
    } else {
        Dem_Error(0x09u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Dem_GetMonitorStatus(Dem_EventIdType EventID,
                                    Dem_MonitorStatusType *MonitorStatus)
{
    const uint32 index = Dem_Lookup(0xb5u, EventID, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (MonitorStatus == NULL_PTR) {
        Dem_Error(0xb5u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *MonitorStatus = Dem_Status[index];
    return E_OK;
}

Std_ReturnType Dem_GetFaultDetectionCounter(Dem_EventIdType EventId,
                                            sint8 *FaultDetectionCounter)
{
    const uint32 index = Dem_Lookup(0x3eu, EventId, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (FaultDetectionCounter == NULL_PTR) {
        Dem_Error(0x3eu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    /* Each half has its own slope. Widen before scaling a 3600 s timer. */
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_COUNTER_BASED) {
        const Aosar_DemCounterClassType *cfg =
            &Aosar_DemCounterClasses[Aosar_DemEvents[index].ClassIndex];
        const sint64 value = Dem_Counters[index];
        const sint64 scaled = (value < 0)
                                  ? ((value * (-128)) / cfg->PassedThreshold)
                                  : ((value * 127) / cfg->FailedThreshold);
        *FaultDetectionCounter = (sint8)scaled;
        return E_OK;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_TIME_BASED) {
        const sint64 elapsed = Dem_Timers[index].Elapsed;
        const sint64 factor = Dem_Timers[index].Failing ? 127 : (-128);
        const sint64 scaled = (elapsed * factor) / (sint64)Dem_Limit(index);
        *FaultDetectionCounter = (sint8)scaled;
        return E_OK;
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
    return DEM_E_NO_FDC_AVAILABLE;
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

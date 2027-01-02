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
#if defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    defined(AOSAR_DEM_DATA_CHANGE_COUNT)
#include "Aosar_DemDtc_Cfg.h"
#endif /* Callbacks using DTC tables */
#if defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) || \
    defined(AOSAR_DEM_MONITOR_CHANGE_COUNT)
#define DEM_MONITOR_NOTIFY
#endif /* General or event-specific notifications */
#if defined(DEM_MONITOR_NOTIFY) || defined(AOSAR_DEM_MONITOR_FDC_COUNT) || \
    defined(AOSAR_DEM_INIT_MONITOR_COUNT) || defined(DEM_STATUS_NOTIFY) || \
    defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) || \
    defined(AOSAR_DEM_DATA_CHANGE_COUNT)
#include "Dem_Externals.h"
#include <stddef.h>
#endif /* Application callbacks */
#include "Rte_Dem_Type.h"
#include "SchM_Dem.h"
#include "Std_Types.h"
#ifdef AOSAR_NATIVE_DEM_STATUS
#include "Dem_Status.h"
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#ifdef DEM_HAS_STORAGE
#include "Dem_Storage.h"
#endif /* defined(DEM_HAS_STORAGE) */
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
    DEM_COLD,    /**< No reports accepted. */
    DEM_EARLY,   /**< Only volatile reports are available. */
    DEM_ACTIVE,  /**< All configured services are ready. */
    DEM_STOPPED, /**< Shutdown complete. Volatile reports remain available. */
    DEM_RETRY_WRITE /**< Storage frozen for a shutdown retry. */
} Dem_PhaseType;

#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
typedef struct
{
    uint32 Elapsed;  /**< Microseconds, capped at the selected threshold. */
    boolean Failing; /**< TRUE for the failed direction. */
    boolean Running; /**< FALSE while reset, frozen or qualified. */
#ifdef DEM_MONITOR_NOTIFY
    boolean Notify; /**< TRUE if the latest report arrived during active Dem. */
#endif /* defined(DEM_MONITOR_NOTIFY) */
} Dem_TimerType;
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
/* SWS_Dem_00263. Resolve application symbols only in the Dem binding. */
typedef Std_ReturnType (*Dem_FdcReaderType)(sint8 *value);

#define DEM_START_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"

static const Dem_FdcReaderType Dem_FdcReaders[] = AOSAR_DEM_MONITOR_FDC_READERS;
_Static_assert((sizeof(Dem_FdcReaders) / sizeof(Dem_FdcReaders[0])) ==
                   (AOSAR_DEM_MONITOR_FDC_COUNT),
               "Invalid Dem monitor FDC readers");

#define DEM_STOP_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
/* SWS_Dem_00256. Bind application functions only in the Dem library. */
typedef Std_ReturnType (*Dem_InitMonitorType)(Dem_InitMonitorReasonType reason);

#define DEM_START_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"

static const Dem_InitMonitorType Dem_InitMonitors[] =
    AOSAR_DEM_INIT_MONITOR_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_InitMonitors) ==
                   (AOSAR_DEM_INIT_MONITOR_COUNT),
               "Invalid Dem monitor initialization callbacks");

#define DEM_STOP_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

#ifdef DEM_MONITOR_NOTIFY
#define DEM_START_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"

#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
static Std_ReturnType (* const Dem_GeneralChange)(Dem_EventIdType id) =
    AOSAR_DEM_GENERAL_MONITOR_CALLBACK;
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
typedef Std_ReturnType (*Dem_MonitorChangeType)(void);
static const Dem_MonitorChangeType Dem_MonitorChanges[] =
    AOSAR_DEM_MONITOR_CHANGE_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_MonitorChanges) ==
                   (AOSAR_DEM_MONITOR_CHANGE_COUNT),
               "Invalid Dem monitor change callbacks");
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */

#define DEM_STOP_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"
#endif /* defined(DEM_MONITOR_NOTIFY) */

#if defined(DEM_STATUS_NOTIFY) || defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) || \
    defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) || \
    defined(AOSAR_DEM_DATA_CHANGE_COUNT)
#define DEM_START_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"

#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
typedef Std_ReturnType (*Dem_GeneralUdsType)(Dem_EventIdType id,
                                             Dem_UdsStatusByteType before,
                                             Dem_UdsStatusByteType after);
static const Dem_GeneralUdsType Dem_GeneralUds = AOSAR_DEM_GENERAL_UDS_CALLBACK;
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
typedef Std_ReturnType (*Dem_UdsChangeType)(Dem_UdsStatusByteType before,
                                            Dem_UdsStatusByteType after);
static const Dem_UdsChangeType Dem_UdsChanges[] =
    AOSAR_DEM_UDS_CHANGE_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_UdsChanges) == (AOSAR_DEM_UDS_CHANGE_COUNT),
               "Invalid Dem UDS change callbacks");
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
typedef Std_ReturnType (*Dem_DtcChangeType)(uint32 code,
                                            Dem_UdsStatusByteType before,
                                            Dem_UdsStatusByteType after);
static const Dem_DtcChangeType Dem_DtcChanges[] =
    AOSAR_DEM_DTC_CHANGE_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_DtcChanges) == (AOSAR_DEM_DTC_CHANGE_COUNT),
               "Invalid Dem DTC change callbacks");
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
typedef Std_ReturnType (*Dem_DataChangeType)(Dem_EventIdType id);
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
static const Dem_DataChangeType Dem_GeneralData =
    AOSAR_DEM_GENERAL_DATA_CALLBACK;
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */
static const Dem_DataChangeType Dem_DataChanges[] =
    AOSAR_DEM_DATA_CHANGE_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_DataChanges) ==
                   (AOSAR_DEM_DATA_CHANGE_COUNT),
               "Invalid Dem data change callbacks");
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
typedef Std_ReturnType (*Dem_ClearAllowedType)(boolean *allowed);
static const Dem_ClearAllowedType Dem_ClearPermissions[] =
    AOSAR_DEM_CLEAR_ALLOWED_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_ClearPermissions) ==
                   (AOSAR_DEM_CLEAR_ALLOWED_COUNT),
               "Invalid Dem clear permission callbacks");
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
typedef Std_ReturnType (*Dem_ClearNotifyType)(uint32 code,
                                              Dem_DTCFormatType format,
                                              Dem_DTCOriginType origin);
static const Dem_ClearNotifyType Dem_ClearListeners[] =
    AOSAR_DEM_CLEAR_NOTIFY_CALLBACKS;
_Static_assert(DEM_TABLE_LENGTH(Dem_ClearListeners) ==
                   (AOSAR_DEM_CLEAR_NOTIFY_COUNT),
               "Invalid Dem clear notification callbacks");
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

#define DEM_STOP_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"
#endif /* Status, data and clear notifications */

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

/* One serial owner. PreInit clears every event before enabling reports.
 * Each class has its own parameter domain, never a shared runtime value. */
static Dem_PhaseType Dem_Phase;
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
static uint32 Dem_Fulfilled;
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
static Dem_InitMonitorReasonType Dem_InitReasons[AOSAR_DEM_INIT_MONITOR_COUNT];
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
static boolean Dem_SettingOff;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef DEM_OWNS_BLOCK
/* Requested before Init, queued during Init, final until shutdown. */
static Std_ReturnType Dem_InitResult;
#endif /* defined(DEM_OWNS_BLOCK) */
static Dem_MonitorStatusType Dem_Status[AOSAR_DEM_EVENT_COUNT];
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
#ifdef DEM_HAS_COUNTER_SLOTS
sint16 Dem_Counters[AOSAR_DEM_EVENT_COUNT];
#else
static sint16 Dem_Counters[AOSAR_DEM_EVENT_COUNT];
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
static Dem_TimerType Dem_Timers[AOSAR_DEM_EVENT_COUNT];
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

/* MISRA C:2025 R17.11 deviation. Det_ReportError stops with DET on. */
#ifdef AOSAR_NATIVE_DEM_STATUS
void Dem_Error(uint8 api, uint8 error)
#else
static void Dem_Error(uint8 api, uint8 error)
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
{
#if (DEM_DEV_ERROR_DETECT) == STD_ON
    (void)Det_ReportError(DEM_MODULE_ID, 0u, api, error);
#else
    (void)api;
    (void)error;
#endif /* (DEM_DEV_ERROR_DETECT) == STD_ON */
}

#ifdef AOSAR_NATIVE_DEM_STATUS
void Dem_ClearProgress(uint32 index)
#else
static void Dem_ClearProgress(uint32 index)
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
{
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    Dem_Counters[index] = 0;
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    Dem_Timers[index].Elapsed = 0u;
    Dem_Timers[index].Running = FALSE;
    Dem_Timers[index].Failing = FALSE;
#ifdef DEM_MONITOR_NOTIFY
    Dem_Timers[index].Notify = FALSE;
#endif /* defined(DEM_MONITOR_NOTIFY) */
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u) && \
    ((AOSAR_DEM_TIME_CLASS_COUNT) == 0u)
    (void)index;
#endif /* Both Dem class counts are zero */
}

#if defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) || \
    defined(AOSAR_DEM_INIT_MONITOR_COUNT) || defined(AOSAR_DEM_UDS_CHANGE_COUNT)
/* First binding at or above the event index, or count if none. */
static uint32 Dem_FirstBinding(const uint16 *indices, uint32 count,
                               uint32 index)
{
    uint32 low = 0u;
    uint32 high = count;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (indices[mid] < index) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}
#endif /* Event-specific callback tables */

#ifdef DEM_UDS_NOTIFY
void Dem_NotifyUds(uint32 index, Dem_UdsStatusByteType before,
                   Dem_UdsStatusByteType after)
{
    /* SWS_Dem_01426, 00016. Each member reports its own event byte. */
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
    (void)Dem_GeneralUds(Aosar_DemEvents[index].EventId, before, after);
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
    uint32 slot = Dem_FirstBinding(Aosar_DemUdsChangeIndices,
                                   AOSAR_DEM_UDS_CHANGE_COUNT, index);
    while ((slot < (AOSAR_DEM_UDS_CHANGE_COUNT)) &&
           (Aosar_DemUdsChangeIndices[slot] == index)) {
        (void)Dem_UdsChanges[slot](before, after);
        ++slot;
    }
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
}
#endif /* defined(DEM_UDS_NOTIFY) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
void Dem_NotifyData(uint32 dtc)
{
    /* SWS_Dem_00475. Combined members share the sampled data but each
     * binding receives its own event ID, including on user memories. */
    for (uint32 i = 0u; i < (AOSAR_DEM_DATA_CHANGE_COUNT); ++i) {
        const uint32 row = Aosar_DemDataChangeIndices[i];
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[row];
        if (link->DtcIndex == dtc) {
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
            if (!Dem_Available(link->EventIndex)) {
                continue;
            }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
            /* SWS_Dem_00475, 00619. One general call per bound event. */
            (void)Dem_GeneralData(link->EventId);
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */
            (void)Dem_DataChanges[i](link->EventId);
        }
    }
}
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
boolean Dem_ClearAllowed(uint32 binding)
{
    /* SWS_Dem_00516. Only a successful callback can deny deletion. */
    boolean allowed = TRUE;
    const Std_ReturnType result = Dem_ClearPermissions[binding](&allowed);
    return (result != E_OK) || allowed;
}
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
void Dem_NotifyClear(boolean start, uint32 dtc, uint32 memory)
{
    const uint32 code = (dtc == (AOSAR_DEM_DTC_COUNT))
                            ? DEM_DTC_GROUP_ALL_DTCS
                            : Aosar_DemDtcs[dtc].Value;
    Dem_DTCOriginType origin = DEM_DTC_ORIGIN_PRIMARY_MEMORY;
    if (memory != 0u) {
        const uint8 id = Aosar_DemMemories[memory].Identifier;
        origin = (Dem_DTCOriginType)(0x0100u + id);
    }
    /* SWS_Dem_91002. Preserve order within each phase. */
    const uint32 first = start ? 0u : (AOSAR_DEM_CLEAR_START_COUNT);
    const uint32 end = start ? (AOSAR_DEM_CLEAR_START_COUNT)
                             : (AOSAR_DEM_CLEAR_NOTIFY_COUNT);
    for (uint32 i = first; i < end; ++i) {
        (void)Dem_ClearListeners[i](code, DEM_DTC_FORMAT_UDS, origin);
    }
}
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
void Dem_NotifyDtc(uint32 code, Dem_UdsStatusByteType before,
                   Dem_UdsStatusByteType after)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_CHANGE_COUNT); ++i) {
        (void)Dem_DtcChanges[i](code, before, after);
    }
}
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

#ifdef DEM_MONITOR_NOTIFY
/* SWS_Dem_01281, 01282, 01289. Notify synchronously after publishing the
 * new monitor byte. Neither early reports nor UDS processing replay it. */
static void Dem_NotifyMonitor(uint32 index, Dem_MonitorStatusType previous)
{
    if ((Dem_Phase != DEM_ACTIVE) || (Dem_Status[index] == previous)) {
        return;
    }
#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
    (void)Dem_GeneralChange(Aosar_DemEvents[index].EventId);
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
    uint32 low = Dem_FirstBinding(Aosar_DemMonitorChangeIndices,
                                  AOSAR_DEM_MONITOR_CHANGE_COUNT, index);
    while ((low < (AOSAR_DEM_MONITOR_CHANGE_COUNT)) &&
           (Aosar_DemMonitorChangeIndices[low] == index)) {
        (void)Dem_MonitorChanges[low]();
        ++low;
    }
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */
}
#endif /* defined(DEM_MONITOR_NOTIFY) */

#ifdef AOSAR_NATIVE_DEM_STATUS
boolean Dem_Ready(uint8 api, boolean early)
{
    if ((Dem_Phase == DEM_ACTIVE) || (early && (Dem_Phase == DEM_EARLY))) {
        return TRUE;
    }
    Dem_Error(api, DEM_E_UNINIT);
    return FALSE;
}

void Dem_ResetMonitor(uint32 index, boolean clearFailure)
#else
static void Dem_ResetMonitor(uint32 index, boolean clearFailure)
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
{
    /* A cycle start must not copy an older UDS failure back into a
     * monitor that was explicitly reset (SWS_Dem_01390). */
#ifdef DEM_MONITOR_NOTIFY
    const Dem_MonitorStatusType previous = Dem_Status[index];
#endif /* defined(DEM_MONITOR_NOTIFY) */
    Dem_ClearProgress(index);
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    if (!Dem_Available(index)) {
        /* Match an initially unavailable monitor. No monitor callback
         * can read this event until it has been enabled again. */
        Dem_Status[index] = 0u;
        return;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    if (clearFailure) {
        Dem_Status[index] = DEM_MONITOR_STATUS_TNCTOC;
    } else {
        Dem_Status[index] |= DEM_MONITOR_STATUS_TNCTOC;
    }
#ifdef DEM_MONITOR_NOTIFY
    Dem_NotifyMonitor(index, previous);
#endif /* defined(DEM_MONITOR_NOTIFY) */
}

#if defined(AOSAR_NATIVE_DEM_DTC) || defined(AOSAR_DEM_ENABLE_CONDITION_COUNT)
/* Both controls use the event's own class. A monitor-internal event
 * has no Dem-owned progress to reset or freeze. */
static void Dem_PauseDebounce(uint32 index)
{
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u) || \
    ((AOSAR_DEM_TIME_CLASS_COUNT) > 0u)
    const Aosar_DemEventConfigType *event = &Aosar_DemEvents[index];
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if ((event->Algorithm == AOSAR_DEM_COUNTER_BASED) &&
        (Aosar_DemCounterClasses[event->ClassIndex].Behavior ==
         AOSAR_DEM_RESET)) {
        Dem_ClearProgress(index);
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (event->Algorithm == AOSAR_DEM_TIME_BASED) {
        if (Aosar_DemTimeClasses[event->ClassIndex].Behavior ==
            AOSAR_DEM_RESET) {
            Dem_ClearProgress(index);
        } else {
            Dem_Timers[index].Running = FALSE;
        }
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#else
    (void)index;
#endif /* At least one Dem debounce class */
}
#endif /* DTC setting or enable conditions */

#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
static boolean Dem_ConditionsMet(uint32 index)
{
    const uint32 required = Aosar_DemEnableMasks[index];
    return (Dem_Fulfilled & required) == required;
}

Std_ReturnType Dem_SetEnableCondition(uint8 EnableConditionID,
                                      boolean ConditionFulfilled)
{
    if (!Dem_Ready(0x39u, FALSE)) {
        return E_NOT_OK;
    }
    if (EnableConditionID >= (AOSAR_DEM_ENABLE_CONDITION_COUNT)) {
        Dem_Error(0x39u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    const uint32 bit = (uint32)1u << EnableConditionID;
    if (ConditionFulfilled) {
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
        /* Only the last missing condition makes the group complete. */
        if ((Dem_Fulfilled & bit) == 0u) {
            for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
                const uint32 event = Aosar_DemInitMonitorIndices[i];
                if ((Aosar_DemEnableMasks[event] & ~Dem_Fulfilled) == bit) {
                    Dem_InitReasons[i] = DEM_INIT_MONITOR_REENABLED;
                }
            }
        }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
        Dem_Fulfilled |= bit;
    } else if ((Dem_Fulfilled & bit) != 0u) {
        Dem_Fulfilled &= ~bit;
        /* SWS_Dem_00654, SWS_Dem_00655. Shared classes still have
         * independent progress for each event in the group. */
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
            if ((Aosar_DemEnableMasks[i] & bit) != 0u) {
                Dem_PauseDebounce(i);
            }
        }
    } else {
        /* Repeated notification of an unfulfilled condition. */
    }
    return E_OK;
}
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
void Dem_RequestMonitorInit(uint32 index, Dem_InitMonitorReasonType reason)
{
    const uint32 slot = Dem_FirstBinding(Aosar_DemInitMonitorIndices,
                                         AOSAR_DEM_INIT_MONITOR_COUNT, index);
    if ((slot < (AOSAR_DEM_INIT_MONITOR_COUNT)) &&
        (Aosar_DemInitMonitorIndices[slot] == index)) {
        /* SWS_Dem_01046. The smaller nonzero reason wins. */
        if ((Dem_InitReasons[slot] == 0u) || (reason < Dem_InitReasons[slot])) {
            Dem_InitReasons[slot] = reason;
        }
    }
}

void Dem_DispatchMonitorInit(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
        const Dem_InitMonitorReasonType reason = Dem_InitReasons[i];
        if (reason != 0u) {
            Dem_InitReasons[i] = 0u;
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
            if (!Dem_Available(Aosar_DemInitMonitorIndices[i])) {
                continue;
            }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
            /* The callback return value cannot veto a completed reset. */
            (void)Dem_InitMonitors[i](reason);
        }
    }
}
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

static void Dem_Qualify(uint32 index, boolean failed)
{
#ifdef AOSAR_NATIVE_DEM_STATUS
    const boolean result = Dem_Record(index, failed);
#else
    const boolean result = failed;
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    Dem_Status[index] = result ? DEM_MONITOR_STATUS_TF : 0u;
}

void Dem_PreInit(void)
{
    if ((Dem_Phase == DEM_RETRY_WRITE) || (Dem_Phase == DEM_ACTIVE)) {
        Dem_Error(0x01u, DEM_E_WRONG_CONDITION);
    } else if (!Dem_ValidConfig()) {
        Dem_Error(0x01u, DEM_E_INIT_FAILED);
    } else {
#ifdef AOSAR_DEM_GENERAL_DATA_CHANGE
        if (Dem_GeneralData == NULL) {
            Dem_Error(0x01u, DEM_E_INIT_FAILED);
            return;
        }
#endif /* defined(AOSAR_DEM_GENERAL_DATA_CHANGE) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_DATA_CHANGE_COUNT); ++i) {
            if (Dem_DataChanges[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_CLEAR_ALLOWED_COUNT); ++i) {
            if (Dem_ClearPermissions[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_CLEAR_NOTIFY_COUNT); ++i) {
            if (Dem_ClearListeners[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_DTC_CHANGE_COUNT); ++i) {
            if (Dem_DtcChanges[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
#ifdef AOSAR_DEM_GENERAL_UDS_CHANGE
        if (Dem_GeneralUds == NULL) {
            Dem_Error(0x01u, DEM_E_INIT_FAILED);
            return;
        }
#endif /* defined(AOSAR_DEM_GENERAL_UDS_CHANGE) */
#ifdef AOSAR_DEM_UDS_CHANGE_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_UDS_CHANGE_COUNT); ++i) {
            if (Dem_UdsChanges[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_UDS_CHANGE_COUNT) */
#ifdef AOSAR_DEM_GENERAL_MONITOR_CHANGE
        if (Dem_GeneralChange == NULL) {
            Dem_Error(0x01u, DEM_E_INIT_FAILED);
            return;
        }
#endif /* defined(AOSAR_DEM_GENERAL_MONITOR_CHANGE) */
#ifdef AOSAR_DEM_MONITOR_CHANGE_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_MONITOR_CHANGE_COUNT); ++i) {
            if (Dem_MonitorChanges[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_MONITOR_CHANGE_COUNT) */
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_MONITOR_FDC_COUNT); ++i) {
            if (Dem_FdcReaders[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
        }
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
            if (Dem_InitMonitors[i] == NULL) {
                Dem_Error(0x01u, DEM_E_INIT_FAILED);
                return;
            }
            Dem_InitReasons[i] = 0u;
        }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
            Dem_ClearProgress(i);
            Dem_Status[i] = DEM_MONITOR_STATUS_TNCTOC;
        }
#ifdef AOSAR_NATIVE_DEM_STATUS
        Dem_StatusPreInit();
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
        Dem_Fulfilled = AOSAR_DEM_ENABLE_INITIAL_MASK;
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
        Dem_Phase = DEM_EARLY;
    }
}

Std_ReturnType Dem_InitAllNvmBlocks(void)
{
    if ((Dem_Phase == DEM_STOPPED) || (Dem_Phase == DEM_RETRY_WRITE)) {
        Dem_Error(0xc6u, DEM_E_UNINIT);
    }
#ifdef DEM_OWNS_BLOCK
    if (Dem_Phase == DEM_EARLY) {
        Dem_InitResult = DEM_PENDING;
        return E_OK;
    }
#endif /* defined(DEM_OWNS_BLOCK) */
    return E_NOT_OK;
}

#ifdef DEM_OWNS_BLOCK
/* Latch the result before the first DTC write or shutdown can replace it. */
static void Dem_UpdateInitialization(boolean finish)
{
    if (Dem_InitResult == DEM_PENDING) {
        Dem_InitResult = Dem_CheckInitialization(finish);
    }
}
#endif /* defined(DEM_OWNS_BLOCK) */

Std_ReturnType Dem_InitAllNvmBlocksGetResult(void)
{
    if (Dem_Phase != DEM_ACTIVE) {
        Dem_Error(0xc7u, DEM_E_UNINIT);
        return E_NOT_OK;
    }
#ifdef DEM_OWNS_BLOCK
    Dem_UpdateInitialization(FALSE);
    return Dem_InitResult;
#else
    return E_NOT_OK;
#endif /* defined(DEM_OWNS_BLOCK) */
}

#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
static sint8 Dem_CounterFdc(uint32 index)
{
    const Aosar_DemCounterClassType *cfg =
        &Aosar_DemCounterClasses[Aosar_DemEvents[index].ClassIndex];
    const sint64 value = Dem_Counters[index];
    const sint64 scaled = (value < 0)
                              ? ((value * (-128)) / cfg->PassedThreshold)
                              : ((value * 127) / cfg->FailedThreshold);
    return (sint8)scaled;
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

/* Widen before scaling a 3600 s timer. */
static sint8 Dem_TimerFdc(uint32 index)
{
    const sint64 elapsed = Dem_Timers[index].Elapsed;
    const sint64 factor = Dem_Timers[index].Failing ? 127 : (-128);
    const sint64 scaled = (elapsed * factor) / (sint64)Dem_Limit(index);
    return (sint8)scaled;
}
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

void Dem_Init(const Dem_ConfigType *ConfigPtr)
{
    if ((ConfigPtr != NULL_PTR) ||
        ((Dem_Phase != DEM_EARLY) && (Dem_Phase != DEM_STOPPED))) {
        Dem_Error(0x02u, DEM_E_INIT_FAILED);
        return;
    }
#ifdef DEM_HAS_STORAGE
#ifdef DEM_OWNS_BLOCK
    const boolean initialize = Dem_InitResult == DEM_PENDING;
    const boolean ready =
        initialize ? Dem_StartInitialization() : Dem_Restore();
    if (!initialize) {
        Dem_InitResult = E_NOT_OK;
    }
#else
    const boolean ready = Dem_Restore();
#endif /* defined(DEM_OWNS_BLOCK) */
    if (!ready) {
        Dem_Error(0x02u, DEM_E_INIT_FAILED);
        return;
    }
#endif /* defined(DEM_HAS_STORAGE) */
#if defined(AOSAR_NATIVE_DEM_DTC) && defined(AOSAR_NATIVE_DEM_NVM)
    Dem_RestoreEntries();
#endif /* DTCs with a status block */
#ifdef AOSAR_NATIVE_DEM_STATUS
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
        /* Restoring a stored counter must respect a closed RESET group. */
        if (!Dem_ConditionsMet(i)) {
            Dem_PauseDebounce(i);
        }
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
        Dem_Status[i] = Dem_ReportedMonitor(i);
#ifdef AOSAR_DEM_FDC_MAXIMA
        /* Seed from restored counters and from volatile progress that
         * survives a direct Init after Shutdown without another PreInit. */
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
        if (Aosar_DemEvents[i].Algorithm == AOSAR_DEM_COUNTER_BASED) {
            Dem_ObserveFdc(i, Dem_CounterFdc(i));
        }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
        if (Aosar_DemEvents[i].Algorithm == AOSAR_DEM_TIME_BASED) {
            Dem_ObserveFdc(i, Dem_TimerFdc(i));
        }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    Dem_Phase = DEM_ACTIVE;
}

void Dem_Shutdown(void)
{
    if ((Dem_Phase != DEM_ACTIVE) && (Dem_Phase != DEM_RETRY_WRITE)) {
        Dem_Error(0x03u, DEM_E_UNINIT);
        return;
    }
#ifdef DEM_OWNS_BLOCK
    Dem_UpdateInitialization(TRUE);
#endif /* defined(DEM_OWNS_BLOCK) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    if (Dem_Phase == DEM_ACTIVE) {
        Dem_ProcessStatus(0x03u);
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#ifdef DEM_HAS_STORAGE
    Dem_Phase = DEM_RETRY_WRITE;
    if (!Dem_Save()) {
        return;
    }
#endif /* defined(DEM_HAS_STORAGE) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    Dem_StatusPreInit();
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_SettingOff = FALSE;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    Dem_Phase = DEM_STOPPED;
}

/* SWS_Dem_00676. Only volatile monitors may report during startup and
 * shutdown. Never expose stale monitor status through a read service. */
static uint32 Dem_Lookup(uint8 api, Dem_EventIdType id, boolean update)
{
#ifdef AOSAR_NATIVE_DEM_STATUS
    if (!(update && (Dem_Phase == DEM_STOPPED)) && !Dem_Ready(api, update)) {
        return AOSAR_DEM_EVENT_COUNT;
    }
#else
    if ((Dem_Phase == DEM_COLD) || (!update && (Dem_Phase != DEM_ACTIVE))) {
        Dem_Error(api, DEM_E_UNINIT);
        return AOSAR_DEM_EVENT_COUNT;
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    const uint32 index = Dem_FindEvent(id);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        if (!Dem_UnavailableEvent(id)) {
            Dem_Error(api, DEM_E_PARAM_DATA);
        }
    }
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    else if (!Dem_Available(index)) {
        return AOSAR_DEM_EVENT_COUNT;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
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
        Dem_Qualify(index, TRUE);
    } else if (value <= cfg->PassedThreshold) {
        value = cfg->PassedThreshold;
        Dem_Qualify(index, FALSE);
    } else {
        /* The last qualified result remains visible. */
    }
#if defined(AOSAR_NATIVE_DEM_DTC) && defined(AOSAR_DEM_COUNTER_FDC)
    /* SWS_Dem_00167. Keep early qualification, not an FDC crossing. */
    if ((Dem_Phase == DEM_ACTIVE) && (cfg->FdcThreshold > 0) &&
        (Dem_Counters[index] < cfg->FdcThreshold) &&
        (value >= cfg->FdcThreshold)) {
        Dem_FdcReached(index);
    }
#endif /* Storage counter trigger */
    Dem_Counters[index] = (sint16)value;
#ifdef AOSAR_DEM_FDC_MAXIMA
    if (value > 0) {
        Dem_ObserveFdc(index, Dem_CounterFdc(index));
    }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
}
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */

#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
/* SWS_Dem_00429, SWS_Dem_00433. Resume frozen progress without
 * restarting a running or already qualified timer. */
static void Dem_Arm(uint32 index, Dem_EventStatusType report)
{
    Dem_TimerType *timer = &Dem_Timers[index];
    const boolean failing = (report == DEM_EVENT_STATUS_PREFAILED) ||
                            (report == DEM_EVENT_STATUS_FAILED);
#ifdef DEM_MONITOR_NOTIFY
    /* A timer armed before Init may qualify after Init (SWS_Dem_01289). */
    timer->Notify = Dem_Phase == DEM_ACTIVE;
#endif /* defined(DEM_MONITOR_NOTIFY) */
    if (timer->Failing != failing) {
        timer->Failing = failing;
        timer->Elapsed = 0u;
    }
    const uint32 limit = Dem_Limit(index);
    if ((report == DEM_EVENT_STATUS_FAILED) ||
        (report == DEM_EVENT_STATUS_PASSED)) {
#if (defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)) && \
    defined(AOSAR_DEM_TIME_FDC)
        /* A final FAILED can advance an unfinished timer in one step. */
        const uint32 threshold =
            Aosar_DemTimeClasses[Aosar_DemEvents[index].ClassIndex]
                .FdcThresholdUs;
        if (failing && (Dem_Phase == DEM_ACTIVE) &&
            (timer->Elapsed < threshold)) {
            Dem_FdcReached(index);
        }
#endif /* Time-based record triggers */
        timer->Elapsed = limit;
#ifdef AOSAR_DEM_FDC_MAXIMA
        if (failing) {
            Dem_ObserveFdc(index, Dem_TimerFdc(index));
        }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
        Dem_Qualify(index, failing);
    }
    timer->Running = timer->Elapsed < limit;
}
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */

#ifdef AOSAR_NATIVE_DEM_DTC
/* The mask uses checked table positions, never sparse origin IDs. */
static boolean Dem_SettingAffected(uint32 dtc)
{
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return FALSE;
    }
#ifdef AOSAR_DEM_DTC_SETTING_EXEMPT_MASK
    const uint32 bit = (uint32)1u << Dem_MemoryOf(dtc);
    return ((AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) & bit) == 0u;
#else
    return TRUE;
#endif /* defined(AOSAR_DEM_DTC_SETTING_EXEMPT_MASK) */
}

boolean Dem_SettingBlocked(uint32 index)
{
    return Dem_SettingOff && Dem_SettingAffected(Dem_EventDtc(index));
}

Std_ReturnType Dem_DisableDTCSetting(uint8 ClientId)
{
    if (!Dem_Client(0x24u, ClientId)) {
        return E_NOT_OK;
    }
    if (!Dem_SettingOff) {
        Dem_SettingOff = TRUE;
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            if (Dem_SettingAffected(link->DtcIndex)) {
                Dem_PauseDebounce(link->EventIndex);
            }
        }
    }
    return E_OK;
}

Std_ReturnType Dem_EnableDTCSetting(uint8 ClientId)
{
    if (!Dem_Client(0x25u, ClientId)) {
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    if (Dem_SettingOff) {
        for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
            const uint32 event = Aosar_DemInitMonitorIndices[i];
            if (Dem_SettingAffected(Dem_EventDtc(event))) {
                Dem_InitReasons[i] = DEM_INIT_MONITOR_REENABLED;
            }
        }
    }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
    Dem_SettingOff = FALSE;
    return E_OK;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#if defined(AOSAR_NATIVE_DEM_DTC) || defined(AOSAR_DEM_ENABLE_CONDITION_COUNT)
static boolean Dem_ReportBlocked(uint32 index)
{
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
    if (!Dem_ConditionsMet(index)) {
        return TRUE;
    }
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
    return Dem_SettingBlocked(index);
#else
    return FALSE;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
}
#endif /* DTC setting or enable conditions */

/* Keep the report and its FDC update together before notifying readers. */
static void Dem_ApplyReport(uint32 index, Dem_EventStatusType report)
{
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u) || \
    ((AOSAR_DEM_TIME_CLASS_COUNT) > 0u)
    const Aosar_DemEventConfigType *event = &Aosar_DemEvents[index];
#endif /* Counter or timer classes */
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if (event->Algorithm == AOSAR_DEM_COUNTER_BASED) {
        Dem_Step(index, &Aosar_DemCounterClasses[event->ClassIndex],
                 report);
        return;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (event->Algorithm == AOSAR_DEM_TIME_BASED) {
        Dem_Arm(index, report);
        return;
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
    /* The validated table leaves only monitor-internal reports. */
    Dem_Qualify(index, report == DEM_EVENT_STATUS_FAILED);
}

/* SWS_Dem_01333. Both reporting APIs use the same validation and
 * qualification. A rejected call must not change either live word. */
static Std_ReturnType Dem_ReportStatus(uint8 api, Dem_EventIdType id,
                                       Dem_EventStatusType report,
                                       const Dem_MonitorDataType *words)
{
    const uint32 index = Dem_Lookup(api, id, TRUE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    const Aosar_DemEventConfigType *event = &Aosar_DemEvents[index];
    const boolean matches =
        (event->ReportingType == AOSAR_DEM_STANDARD_REPORTING) ==
        (words == NULL_PTR);
#ifdef AOSAR_NATIVE_DEM_DTC
    if ((report == DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED) &&
        (event->Algorithm == AOSAR_DEM_MONITOR_INTERNAL) && matches) {
        if (Dem_ReportBlocked(index)) {
            return E_NOT_OK;
        }
        if (Dem_Phase == DEM_ACTIVE) {
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
            Dem_ReportWords(index, words);
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
            Dem_FdcReached(index);
        }
        return E_OK;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    if (report > DEM_EVENT_STATUS_PREFAILED) {
        Dem_Error(api, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    if (!matches || ((event->Algorithm == AOSAR_DEM_MONITOR_INTERNAL) &&
                     (report > DEM_EVENT_STATUS_FAILED))) {
        Dem_Error(api, DEM_E_WRONG_CONFIGURATION);
        return E_NOT_OK;
    }
#if defined(AOSAR_NATIVE_DEM_DTC) || defined(AOSAR_DEM_ENABLE_CONDITION_COUNT)
    if (Dem_ReportBlocked(index)) {
        return E_NOT_OK;
    }
#endif /* DTC setting or enable conditions */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    Dem_ReportWords(index, words);
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    /* A new report starts from the requested baseline, even before
     * the next scheduled UDS update. Invalid reports take no action. */
    Dem_ApplyResetProgress(index);
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#ifdef DEM_MONITOR_NOTIFY
    const Dem_MonitorStatusType previous = Dem_Status[index];
#endif /* defined(DEM_MONITOR_NOTIFY) */
    Dem_ApplyReport(index, report);
#ifdef DEM_MONITOR_NOTIFY
    Dem_NotifyMonitor(index, previous);
#endif /* defined(DEM_MONITOR_NOTIFY) */
    return E_OK;
}

Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus)
{
    return Dem_ReportStatus(0x04u, EventId, EventStatus, NULL_PTR);
}

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
Std_ReturnType Dem_SetEventStatusWithMonitorData(
    Dem_EventIdType EventId, Dem_EventStatusType EventStatus,
    Dem_MonitorDataType monitorData0, Dem_MonitorDataType monitorData1)
{
    const Dem_MonitorDataType words[2] = { monitorData0, monitorData1 };
    return Dem_ReportStatus(0xbdu, EventId, EventStatus, words);
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

void Dem_MainFunction(void)
{
#ifdef DEM_OWNS_BLOCK
    if (Dem_Phase == DEM_ACTIVE) {
        Dem_UpdateInitialization(TRUE);
    }
#endif /* defined(DEM_OWNS_BLOCK) */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if ((Dem_Phase != DEM_COLD) && (Dem_Phase != DEM_RETRY_WRITE)) {
        const uint32 period = AOSAR_DEM_MAIN_PERIOD_US;
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
            Dem_TimerType *timer = &Dem_Timers[i];
#ifdef AOSAR_NATIVE_DEM_STATUS
            if (timer->Running) {
                Dem_ApplyResetProgress(i);
            }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
            if (timer->Running) {
                const uint32 limit = Dem_Limit(i);
                const uint32 previous = timer->Elapsed;
#ifdef DEM_MONITOR_NOTIFY
                const Dem_MonitorStatusType before = Dem_Status[i];
#endif /* defined(DEM_MONITOR_NOTIFY) */
                if ((limit - previous) <= period) {
                    timer->Elapsed = limit;
                    timer->Running = FALSE;
                    Dem_Qualify(i, timer->Failing);
                } else {
                    timer->Elapsed += period;
                }
#ifdef AOSAR_DEM_FDC_MAXIMA
                if (timer->Failing) {
                    Dem_ObserveFdc(i, Dem_TimerFdc(i));
                }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#if defined(AOSAR_NATIVE_DEM_DTC) && defined(AOSAR_DEM_TIME_FDC)
                const uint32 trigger =
                    Aosar_DemTimeClasses[Aosar_DemEvents[i].ClassIndex]
                        .FdcThresholdUs;
                if ((Dem_Phase == DEM_ACTIVE) && timer->Failing &&
                    (previous < trigger) && (timer->Elapsed >= trigger)) {
                    Dem_FdcReached(i);
                }
#endif /* Storage timer trigger */
#ifdef DEM_MONITOR_NOTIFY
                if (timer->Notify && !timer->Running) {
                    Dem_NotifyMonitor(i, before);
                }
#endif /* defined(DEM_MONITOR_NOTIFY) */
            }
        }
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#ifdef AOSAR_NATIVE_DEM_STATUS
    if (Dem_Phase == DEM_ACTIVE) {
        Dem_ProcessStatus(0x55u);
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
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

/* SWS_Dem_01346. An unavailable event is a known key without a
 * monitor row. Reject unknown IDs without modifying the destination. */
Std_ReturnType Dem_GetEventAvailable(Dem_EventIdType EventId,
                                     boolean *AvailableStatus)
{
    if (Dem_Phase != DEM_ACTIVE) {
        Dem_Error(0xbeu, DEM_E_UNINIT);
        return E_NOT_OK;
    }
    const uint32 index = Dem_FindEvent(EventId);
    const boolean active = index < (AOSAR_DEM_EVENT_COUNT);
    if (!active && !Dem_UnavailableEvent(EventId)) {
        Dem_Error(0xbeu, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    if (AvailableStatus == NULL_PTR) {
        Dem_Error(0xbeu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    *AvailableStatus = active && Dem_Available(index);
#else
    *AvailableStatus = active;
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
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

Std_ReturnType Dem_ResetMonitorStatus(Dem_EventIdType EventId)
{
    const uint32 index = Dem_Lookup(0xc5u, EventId, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    /* SWS_Dem_01401. Check the synchronous monitor even if the UDS
     * update or a requested cycle restart is still pending. */
    if ((Dem_Status[index] & DEM_MONITOR_STATUS_TNCTOC) == 0u) {
        return E_NOT_OK;
    }
    Dem_ResetMonitor(index, TRUE);
    return E_OK;
}

/* Both read services use the same rounding. The optional monitor callback
 * belongs only to Dem_GetFaultDetectionCounter. */
static boolean Dem_DebouncedFdc(uint32 index, sint8 *value)
{
#if (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_COUNTER_BASED) {
        *value = Dem_CounterFdc(index);
        return TRUE;
    }
#endif /* (AOSAR_DEM_COUNTER_CLASS_COUNT) > 0u */
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
    if (Aosar_DemEvents[index].Algorithm == AOSAR_DEM_TIME_BASED) {
        *value = Dem_TimerFdc(index);
        return TRUE;
    }
#endif /* (AOSAR_DEM_TIME_CLASS_COUNT) > 0u */
#if ((AOSAR_DEM_COUNTER_CLASS_COUNT) == 0u) && \
    ((AOSAR_DEM_TIME_CLASS_COUNT) == 0u)
    (void)index;
    (void)value;
#endif /* Monitor-internal events only */
    return FALSE;
}

Std_ReturnType Dem_GetDebouncingOfEvent(Dem_EventIdType EventId,
                                         Dem_DebouncingStateType *DebouncingState)
{
    const uint32 index = Dem_Lookup(0x9fu, EventId, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (DebouncingState == NULL_PTR) {
        Dem_Error(0x9fu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    sint8 fdc = 0;
    if (!Dem_DebouncedFdc(index, &fdc)) {
        return E_NOT_OK;
    }
    /* SWS_Dem_00844. Only the endpoints complete a test. */
    Dem_DebouncingStateType state = 0u;
    if (fdc == 127) {
        state = DEM_FINALLY_DEFECTIVE | DEM_TEST_COMPLETE;
    } else if (fdc == (-128)) {
        state = DEM_TEST_COMPLETE;
    } else if (fdc > 0) {
        state = DEM_TEMPORARILY_DEFECTIVE;
    } else if (fdc < 0) {
        state = DEM_TEMPORARILY_HEALED;
    } else {
        /* Zero FDC has no direction or completion bits. */
    }
    /* SWS_Dem_01000. Completion alone cannot authorize DTR updates. */
    boolean permitted = (state & DEM_TEST_COMPLETE) != 0u;
#ifdef AOSAR_DEM_ENABLE_CONDITION_COUNT
    permitted = permitted && Dem_ConditionsMet(index);
#endif /* defined(AOSAR_DEM_ENABLE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    permitted = permitted && Dem_StorageMet(index);
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    if (permitted) {
        state |= DEM_DTR_UPDATE;
    }
    *DebouncingState = state;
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
    if (Dem_DebouncedFdc(index, FaultDetectionCounter)) {
        return E_OK;
    }
#ifdef AOSAR_DEM_MONITOR_FDC_COUNT
    /* Only monitor-internal events remain. SWS_Dem_00264, 00439.
     * A failed reader may have written an invalid value. */
    const uint16 reader = Aosar_DemEvents[index].ClassIndex;
    if (reader < (AOSAR_DEM_MONITOR_FDC_COUNT)) {
        sint8 value = 0;
        const Std_ReturnType result = Dem_FdcReaders[reader](&value);
        if (result == E_OK) {
#ifdef AOSAR_DEM_FDC_MAXIMA
            Dem_ObserveFdc(index, value);
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
            *FaultDetectionCounter = value;
        }
        return result;
    }
#endif /* defined(AOSAR_DEM_MONITOR_FDC_COUNT) */
    return DEM_E_NO_FDC_AVAILABLE;
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

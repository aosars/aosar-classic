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
 * @file Dem_Status.c
 * @brief Process qualified reports, operation cycles and UDS selections.
 */

#include "Dem_Status.h"
#include "Aosar_Dem.h"
#include "Aosar_DemCycle_Cfg.h"
#include "Dem.h"
#include "Dem_Config.h"
#include "Std_Types.h"
#ifdef DEM_HAS_IMMEDIATE
#include "Dem_Storage.h"
#endif /* defined(DEM_HAS_IMMEDIATE) */

/* One deferred update per event. Keep both the failure edge and the
 * last result. A fail followed by a pass still counts as a failed trip. */
typedef struct
{
    boolean Failed;  /**< At least one failure in this batch. */
    boolean Passed;  /**< Last qualified result was passed. */
    uint8 Threshold; /**< Last requested threshold, zero if unchanged. */
    uint8 Limit;     /**< Lowest requested threshold for preexisting trips. */
    uint8 FailureLimit; /**< Lowest threshold since the first new failure. */
    boolean Original; /**< First failure preceded the first threshold change. */
    uint8 Indicator;  /**< Zero unchanged, one off, two on. */
#ifdef DEM_HAS_IMMEDIATE
    boolean Fdc; /**< A storage threshold was reached before processing. */
#endif           /* defined(DEM_HAS_IMMEDIATE) */
} Dem_UpdateType;

#ifdef AOSAR_NATIVE_DEM_DTC
typedef enum
{
    DEM_CLEAR_IDLE,      /**< Selection may be replaced. */
    DEM_CLEAR_REQUESTED, /**< Clear on the next scheduled update. */
    DEM_CLEAR_DONE       /**< Keep the result until the client polls. */
} Dem_ClearStateType;

typedef struct
{
    Std_ReturnType Result; /**< E_NOT_OK if the host client has no selection. */
    uint32 Memory;         /**< Valid for an accepted selection. */
    uint32 Dtc;            /**< Table index or the DTC count for all codes. */
    Dem_ClearStateType Clear; /**< Only client zero can request or poll. */
} Dem_SelectionType;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#ifdef AOSAR_NATIVE_DEM_NVM
Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#else
static Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
static boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#ifdef DEM_HAS_IMMEDIATE
boolean Dem_Occurred[AOSAR_DEM_DTC_IMMEDIATE_COUNT];
#endif /* defined(DEM_HAS_IMMEDIATE) */
static Dem_UpdateType Dem_Pending[AOSAR_DEM_EVENT_COUNT];
/* The cycle count means idle, even with cycle ID 255 in use. */
static uint32 Dem_Restart;
#ifdef AOSAR_NATIVE_DEM_DTC
static Dem_SelectionType Dem_Selected;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

void Dem_StatusPreInit(void)
{
    Dem_Restart = AOSAR_DEM_CYCLE_COUNT;
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_Qualified[i] = FALSE;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_History[i].Bits = DEM_INITIAL_UDS;
        Dem_History[i].Previous = 0u;
        Dem_History[i].Threshold =
            Aosar_DemEventCycles[i].ConfirmationThreshold;
        Dem_Pending[i] = (Dem_UpdateType){ 0 };
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_Selected.Result = E_NOT_OK;
    Dem_Selected.Clear = DEM_CLEAR_IDLE;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_Occurred[i] = FALSE;
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
}

/* SWS_Dem_01326. Do not turn a restored counter into a new report. */
static Dem_MonitorStatusType Dem_Monitor(uint32 index)
{
    const uint8 bits = Dem_History[index].Bits;
    Dem_MonitorStatusType status = bits & DEM_UDS_STATUS_TF;
    if ((bits & DEM_UDS_STATUS_TNCTOC) != 0u) {
        status |= DEM_MONITOR_STATUS_TNCTOC;
    }
    return status;
}

Dem_MonitorStatusType Dem_InitialMonitor(uint32 index)
{
    const Dem_UpdateType *update = &Dem_Pending[index];
    if (update->Passed &&
        (Aosar_DemEventCycles[index].Recoverable ||
         ((Dem_History[index].Bits & DEM_UDS_STATUS_TFTOC) == 0u))) {
        return 0u;
    }
    return update->Failed ? DEM_MONITOR_STATUS_TF : Dem_Monitor(index);
}

static uint32 Dem_Event(uint8 api, Dem_EventIdType id, boolean early)
{
    if (!Dem_Ready(api, early)) {
        return AOSAR_DEM_EVENT_COUNT;
    }
    const uint32 index = Dem_FindEvent(id);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        Dem_Error(api, DEM_E_PARAM_DATA);
    }
    return index;
}

Std_ReturnType Dem_GetEventUdsStatus(Dem_EventIdType EventId,
                                     Dem_UdsStatusByteType *UDSStatusByte)
{
    const uint32 i = Dem_Event(0xb6u, EventId, FALSE);
    if (i == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (UDSStatusByte == NULL_PTR) {
        Dem_Error(0xb6u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *UDSStatusByte = Dem_History[i].Bits;
    return E_OK;
}

static uint32 Dem_Cycle(uint8 api, uint8 id, boolean dependent)
{
    if (Dem_Ready(api, !dependent)) {
        for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
            if ((Aosar_DemCycles[i].Id == id) &&
                (!dependent || Aosar_DemCycles[i].Dependent)) {
                return i;
            }
        }
        Dem_Error(api, DEM_E_WRONG_CONFIGURATION);
    }
    return AOSAR_DEM_CYCLE_COUNT;
}

Std_ReturnType Dem_RestartOperationCycle(uint8 OperationCycleId)
{
    const uint32 i = Dem_Cycle(0x08u, OperationCycleId, FALSE);
    if ((i == (AOSAR_DEM_CYCLE_COUNT)) ||
        (Dem_Restart != (AOSAR_DEM_CYCLE_COUNT))) {
        return E_NOT_OK;
    }
    Dem_Restart = i;
    return E_OK;
}

Std_ReturnType Dem_SetCycleQualified(uint8 OperationCycleId)
{
    const uint32 i = Dem_Cycle(0x56u, OperationCycleId, TRUE);
    if (i == (AOSAR_DEM_CYCLE_COUNT)) {
        return E_NOT_OK;
    }
    Dem_Qualified[i] = TRUE;
    return E_OK;
}

Std_ReturnType Dem_GetCycleQualified(uint8 OperationCycleId,
                                     boolean *isQualified)
{
    const uint32 i = Dem_Cycle(0xabu, OperationCycleId, TRUE);
    if (i == (AOSAR_DEM_CYCLE_COUNT)) {
        return E_NOT_OK;
    }
    if (isQualified == NULL_PTR) {
        Dem_Error(0xabu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *isQualified = Dem_Qualified[i];
    return E_OK;
}

static uint8 Dem_LowerLimit(uint8 limit, uint8 threshold)
{
    return ((limit == 0u) || (threshold < limit)) ? threshold : limit;
}

Std_ReturnType
Dem_SetEventConfirmationThresholdCounter(Dem_EventIdType EventId,
                                         uint8 FailureCycleCounterThreshold)
{
    const uint32 i = Dem_Event(0x57u, EventId, TRUE);
    if (i == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (FailureCycleCounterThreshold == 0u) {
        Dem_Error(0x57u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    if (!Aosar_DemEventCycles[i].Adaptable) {
        return E_NOT_OK;
    }
    Dem_UpdateType *update = &Dem_Pending[i];
    update->Threshold = FailureCycleCounterThreshold;
    update->Limit = Dem_LowerLimit(update->Limit, FailureCycleCounterThreshold);
    if (update->Failed) {
        update->FailureLimit =
            Dem_LowerLimit(update->FailureLimit, FailureCycleCounterThreshold);
    }
    return E_OK;
}

Std_ReturnType Dem_SetWIRStatus(Dem_EventIdType EventId, boolean WIRStatus)
{
    const uint32 i = Dem_Event(0x7au, EventId, FALSE);
    if (i == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    Dem_Pending[i].Indicator = WIRStatus ? 2u : 1u;
    return E_OK;
}

boolean Dem_Record(uint32 index, boolean failed)
{
    Dem_UpdateType *update = &Dem_Pending[index];
    const Dem_HistoryType *state = &Dem_History[index];
    if (failed) {
        if (!update->Failed) {
            update->Original = update->Threshold == 0u;
            update->FailureLimit = update->Threshold;
        }
        update->Failed = TRUE;
        update->Passed = FALSE;
    } else if (Aosar_DemEventCycles[index].Recoverable ||
               (!update->Failed &&
                ((state->Bits & DEM_UDS_STATUS_TFTOC) == 0u))) {
        update->Passed = TRUE;
    }
    return !update->Passed;
}

#ifdef DEM_HAS_IMMEDIATE
void Dem_FdcReached(uint32 index)
{
    Dem_Pending[index].Fdc = TRUE;
}
#endif /* defined(DEM_HAS_IMMEDIATE) */

static void Dem_Apply(uint32 i)
{
    Dem_HistoryType *state = &Dem_History[i];
    const Dem_UpdateType *update = &Dem_Pending[i];
    /* Apply a lowered threshold to trips that existed at the time.
     * Raising it before the first failure must not qualify that failure. */
    const uint32 previous =
        (uint32)state->Previous +
        (((state->Bits & DEM_UDS_STATUS_TFTOC) != 0u) ? 1u : 0u);
    const uint8 original = state->Threshold;
    if (update->Threshold != 0u) {
        state->Threshold = update->Threshold;
    }
    if (update->Failed || update->Passed) {
        state->Bits &=
            (0xffu ^ (DEM_UDS_STATUS_TNCSLC | DEM_UDS_STATUS_TNCTOC));
        if (update->Failed) {
            state->Bits |= DEM_UDS_STATUS_TF | DEM_UDS_STATUS_TFTOC |
                           DEM_UDS_STATUS_PDTC | DEM_UDS_STATUS_TFSLC;
        }
        if (update->Passed && (Aosar_DemEventCycles[i].Recoverable ||
                               ((state->Bits & DEM_UDS_STATUS_TFTOC) == 0u))) {
            state->Bits &= (0xffu ^ DEM_UDS_STATUS_TF);
        }
    }
    const uint32 count =
        (uint32)state->Previous +
        (((state->Bits & DEM_UDS_STATUS_TFTOC) != 0u) ? 1u : 0u);
    if ((update->Original && (count >= original)) ||
        ((update->Limit != 0u) && (previous >= update->Limit)) ||
        ((update->FailureLimit != 0u) && (count >= update->FailureLimit))) {
        state->Bits |= DEM_UDS_STATUS_CDTC;
        state->Previous = 0u;
    }
    if (update->Indicator == 2u) {
        state->Bits |= DEM_UDS_STATUS_WIR;
    } else if (update->Indicator == 1u) {
        state->Bits &= (0xffu ^ DEM_UDS_STATUS_WIR);
    } else {
        /* Preserve the last external request. */
    }
}

/* Walk the already checked acyclic graph without depending on ID order.
 * Compute the entire set before consuming any qualification. */
static void Dem_RestartCycles(void)
{
    boolean restart[AOSAR_DEM_CYCLE_COUNT];
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        uint32 node = i;
        while ((node != Dem_Restart) && Dem_Qualified[node] &&
               Aosar_DemCycles[node].Dependent) {
            node = Aosar_DemCycles[node].LeadingIndex;
        }
        restart[i] = node == Dem_Restart;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        if (restart[i]) {
            Dem_Qualified[i] = FALSE;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        if (restart[Aosar_DemEventCycles[i].CycleIndex]) {
            Dem_HistoryType *state = &Dem_History[i];
            if ((state->Bits & DEM_UDS_STATUS_TFTOC) != 0u) {
                if ((state->Bits & DEM_UDS_STATUS_CDTC) == 0u) {
                    /* Below the threshold, so Previous is at most 253. */
                    ++state->Previous;
                }
            } else if ((state->Bits & DEM_UDS_STATUS_TNCTOC) == 0u) {
                state->Previous = 0u;
                state->Bits &= (0xffu ^ DEM_UDS_STATUS_PDTC);
            } else {
                /* Untested cycles do not interrupt confirmation progress. */
            }
            state->Bits &= (0xffu ^ DEM_UDS_STATUS_TFTOC);
            state->Bits |= DEM_UDS_STATUS_TNCTOC;
            Dem_ResetMonitor(i, Dem_Monitor(i));
        }
    }
    Dem_Restart = AOSAR_DEM_CYCLE_COUNT;
}

#ifdef AOSAR_NATIVE_DEM_DTC
static boolean Dem_Client(uint8 api, uint8 client)
{
    if (!Dem_Ready(api, FALSE)) {
        return FALSE;
    }
    if (client != 0u) {
        Dem_Error(api, DEM_E_PARAM_DATA);
        return FALSE;
    }
    return TRUE;
}

static uint32 Dem_Memory(Dem_DTCOriginType origin)
{
    if (origin == DEM_DTC_ORIGIN_PRIMARY_MEMORY) {
        return 0u;
    }
    for (uint32 i = 1u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        if (origin == (0x0100u + Aosar_DemMemories[i].Identifier)) {
            return i;
        }
    }
    return AOSAR_DEM_DTC_MEMORY_COUNT;
}

Std_ReturnType
Dem_GetDTCStatusAvailabilityMask(uint8 ClientId,
                                 Dem_UdsStatusByteType *DTCStatusMask,
                                 Dem_DTCOriginType DTCOrigin)
{
    if (!Dem_Client(0x16u, ClientId)) {
        return E_NOT_OK;
    }
    if (DTCStatusMask == NULL_PTR) {
        Dem_Error(0x16u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    const uint32 memory = Dem_Memory(DTCOrigin);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        Dem_Error(0x16u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    *DTCStatusMask = Aosar_DemMemories[memory].StatusMask;
    return E_OK;
}

Std_ReturnType Dem_GetDTCOfEvent(Dem_EventIdType EventId,
                                 Dem_DTCFormatType DTCFormat,
                                 uint32 *DTCOfEvent)
{
    const uint32 index = Dem_Event(0x0du, EventId, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (DTCOfEvent == NULL_PTR) {
        Dem_Error(0x0du, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (DTCFormat == DEM_DTC_FORMAT_UDS) {
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            if (link->EventIndex == index) {
                *DTCOfEvent = Aosar_DemDtcs[link->DtcIndex].Value;
                return E_OK;
            }
        }
    }
    return DEM_E_NO_DTC_AVAILABLE;
}

/* SWS_Dem_01254. Record invalid selections too, so a failed lookup can
 * never leave a previous code selected for clearing. */
Std_ReturnType Dem_SelectDTC(uint8 ClientId, uint32 DTC,
                             Dem_DTCFormatType DTCFormat,
                             Dem_DTCOriginType DTCOrigin)
{
    if (!Dem_Client(0xb7u, ClientId)) {
        return E_NOT_OK;
    }
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        return DEM_BUSY;
    }
    /* SWS_Dem_01304. A completed clear never blocks a new selection. */
    Dem_Selected.Clear = DEM_CLEAR_IDLE;
    const uint32 memory = Dem_Memory(DTCOrigin);
    Dem_Selected.Memory = memory;
    Dem_Selected.Dtc = AOSAR_DEM_DTC_COUNT;
    Dem_Selected.Result = DEM_WRONG_DTC;
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        Dem_Selected.Result = DEM_WRONG_DTCORIGIN;
    } else if (DTCFormat == DEM_DTC_FORMAT_UDS) {
        if (DTC == DEM_DTC_GROUP_ALL_DTCS) {
            Dem_Selected.Result = E_OK;
        } else {
            for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
                if ((Aosar_DemDtcs[i].Value == DTC) &&
                    (Dem_MemoryOf(i) == memory)) {
                    Dem_Selected.Dtc = i;
                    Dem_Selected.Result = E_OK;
                    break;
                }
            }
        }
    } else {
        /* Unsupported format. */
    }
    return E_OK;
}

/* SWS_Dem_01261 and SWS_Dem_01299 cover a missing selection. */
static Std_ReturnType Dem_Selection(uint8 api)
{
    if (Dem_Selected.Result == E_NOT_OK) {
        Dem_Error(api, DEM_E_WRONG_CONDITION);
        return DEM_WRONG_DTC;
    }
    return Dem_Selected.Result;
}

Std_ReturnType Dem_GetStatusOfDTC(uint8 ClientId, uint8 *DTCStatus)
{
    if (!Dem_Client(0x15u, ClientId)) {
        return E_NOT_OK;
    }
    if (DTCStatus == NULL_PTR) {
        Dem_Error(0x15u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        return DEM_BUSY;
    }
    if (Dem_Selected.Result != E_OK) {
        return Dem_Selection(0x15u);
    }
    if (Dem_Selected.Dtc == (AOSAR_DEM_DTC_COUNT)) {
        return DEM_WRONG_DTC;
    }
    uint8 combined = 0u;
    boolean found = FALSE;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == Dem_Selected.Dtc) {
            combined |= Dem_History[link->EventIndex].Bits;
            found = TRUE;
        }
    }
    if (!found) {
        return DEM_NO_SUCH_ELEMENT;
    }
    /* Table 7.3. Evaluate both readiness exclusions on the unmasked OR. */
    if ((combined & DEM_UDS_STATUS_TFSLC) != 0u) {
        combined &= (0xffu ^ DEM_UDS_STATUS_TNCSLC);
    }
    if ((combined & DEM_UDS_STATUS_TFTOC) != 0u) {
        combined &= (0xffu ^ DEM_UDS_STATUS_TNCTOC);
    }
    *DTCStatus = combined & Aosar_DemMemories[Dem_Selected.Memory].StatusMask;
    return E_OK;
}

Std_ReturnType Dem_ClearDTC(uint8 ClientId)
{
    if (!Dem_Client(0x23u, ClientId)) {
        return E_NOT_OK;
    }
    if (Dem_Selected.Result != E_OK) {
        return Dem_Selection(0x23u);
    }
    if (Dem_Selected.Clear == DEM_CLEAR_DONE) {
        Dem_Selected.Clear = DEM_CLEAR_IDLE;
        return E_OK;
    }
    Dem_Selected.Clear = DEM_CLEAR_REQUESTED;
    return DEM_PENDING;
}

static boolean Dem_Matches(uint32 dtc)
{
    return (Dem_Selected.Dtc == dtc) ||
           ((Dem_Selected.Dtc == (AOSAR_DEM_DTC_COUNT)) &&
            (Dem_MemoryOf(dtc) == Dem_Selected.Memory));
}

static void Dem_ClearSelected(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (Dem_Matches(link->DtcIndex)) {
            Dem_HistoryType *state = &Dem_History[link->EventIndex];
            state->Bits = DEM_INITIAL_UDS;
            state->Previous = 0u;
            Dem_ResetMonitor(link->EventIndex, DEM_MONITOR_STATUS_TNCTOC);
        }
    }
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        if (Dem_Matches(Aosar_DemImmediateDtcs[i])) {
            Dem_Occurred[i] = FALSE;
        }
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
    Dem_Selected.Clear = DEM_CLEAR_DONE;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef DEM_HAS_IMMEDIATE
/* The first occurrence belongs to the DTC, not to a particular member.
 * Evaluate it before a restart resets the counter or a clear drops history. */
static void Dem_Triggers(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        const uint32 event = link->EventIndex;
        const Dem_UpdateType *update = &Dem_Pending[event];
        if (update->Failed || update->Fdc || (update->Threshold != 0u)) {
            const uint32 dtc = link->DtcIndex;
            const uint32 first = Dem_FirstIndex(dtc);
            if ((first < (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) &&
                !Dem_Occurred[first]) {
                const Aosar_DemStorageTriggerType trigger =
                    Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger;
                const uint8 mask = (trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED)
                                       ? DEM_UDS_STATUS_CDTC
                                       : DEM_UDS_STATUS_TFSLC;
                if (((Dem_History[event].Bits & mask) != 0u) ||
                    ((trigger == AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD) &&
                     update->Fdc)) {
                    Dem_Occurred[first] = TRUE;
                    Dem_StoreFirst(first);
                }
            }
        }
    }
}
#endif /* defined(DEM_HAS_IMMEDIATE) */

void Dem_ProcessStatus(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_Apply(i);
    }
#ifdef DEM_HAS_IMMEDIATE
    Dem_Triggers();
#endif /* defined(DEM_HAS_IMMEDIATE) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_Pending[i] = (Dem_UpdateType){ 0 };
    }
    if (Dem_Restart != (AOSAR_DEM_CYCLE_COUNT)) {
        Dem_RestartCycles();
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        Dem_ClearSelected();
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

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
 * @file Dem_Status.h
 * @brief Internal contract between qualification, deferred status and storage.
 */

#ifndef DEM_STATUS_H
#define DEM_STATUS_H

#include "Dem.h"
#include "Dem_Config.h"
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

/** @brief Uncompleted since clear and in this cycle (SWS_Dem_00385). */
#define DEM_INITIAL_UDS 0x50u

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
/**
 * @brief Read the committed availability after resolving an event key.
 * @param[in] index Valid event table index.
 * @return TRUE if the event participates in monitoring.
 */
boolean Dem_Available(uint32 index);
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
/** @brief Check all assigned storage conditions for a valid event row. */
boolean Dem_StorageMet(uint32 index);
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */

/** @brief DMC event rows encode the ID separately from history. */
typedef struct
{
    Dem_UdsStatusByteType Bits; /**< UDS bits with external WIR only. */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    boolean CountFailure; /**< Storage permitted on a failure this cycle. */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    boolean Reported; /**< Qualified while a storage condition was false. */
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    boolean Unavailable; /**< Committed runtime exclusion. */
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    uint8 Previous;  /**< Completed failed cycles. Excludes the active cycle. */
    uint8 Threshold; /**< Confirmation limit, 1 through 255. */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    boolean Retired; /**< Old pending bit, excluded from confirmation. */
#endif               /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_FDC_MAXIMA
    uint8 CycleMax; /**< Positive peak since the last cycle restart. */
    uint8 ClearMax; /**< Positive peak since the last clear. */
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
} Dem_HistoryType;

#ifdef AOSAR_NATIVE_DEM_DTC
/* One code per slot, oldest first. A destination holds at most 255
 * distinct codes and never more than the total number of mappings. */
#define DEM_ENTRY_LIMIT \
    (((AOSAR_DEM_EVENT_DTC_COUNT) < 255u) ? (AOSAR_DEM_EVENT_DTC_COUNT) : 255u)

#ifdef AOSAR_DEM_CYCLE_COUNTERS
typedef struct
{
    uint8 SinceLast;  /**< Completed cycles since the latest failure. */
    uint8 SinceFirst; /**< Completed cycles since admission. */
    uint8 Failed;     /**< Completed cycles with a failed member. */
#ifdef AOSAR_DEM_TESTED_CYCLES
    uint8 TestedLast;  /**< Tested cycles since the latest failure. */
    uint8 TestedFirst; /**< Tested cycles since admission. */
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
} Dem_CycleCountsType;
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

typedef struct
{
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    Dem_CycleCountsType Cycles[DEM_ENTRY_LIMIT]; /**< Volatile per slot. */
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
    uint8 Occurrences[DEM_ENTRY_LIMIT]; /**< One per occupied slot. */
#endif                                  /* defined(AOSAR_DEM_OCCURRENCE) */
    uint16 Codes[DEM_ENTRY_LIMIT];      /**< Occupied prefix of DTC indices. */
    uint8 Count;      /**< Valid entries in chronological order. */
    boolean Overflow; /**< Sticky until a clear of this origin. */
} Dem_MemoryStateType;

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
/* Transfer sampled bytes only. Internal elements are evaluated on read. */
extern uint8 Dem_ExternalData[AOSAR_DEM_EXTERNAL_BYTES];
extern boolean Dem_ExternalPresent[AOSAR_DEM_EXTERNAL_RECORD_COUNT];
extern boolean Dem_ExternalFdc[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */

/* Owned by Dem_Entries. Only restore and shutdown transfer the prefix. */
extern Dem_MemoryStateType Dem_Memories[AOSAR_DEM_DTC_MEMORY_COUNT];
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
/* Status owns complete frames. Storage transfers only validated images. */
extern uint8 Dem_FrameData[AOSAR_DEM_FREEZE_BYTES];
extern uint8 Dem_FrameCount[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
extern boolean Dem_FramePresent[AOSAR_DEM_FREEZE_RECORD_COUNT];
#ifdef DEM_FRAME_FDC
extern boolean Dem_FdcCaptured[AOSAR_DEM_DTC_COUNT];
#endif /* defined(DEM_FRAME_FDC) */
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

static inline boolean Dem_ConfiguredFrames(uint32 dtc)
{
    return Aosar_DemMemories[Dem_MemoryOf(dtc)].Numeration ==
           AOSAR_DEM_FF_RECNUM_CONFIGURED;
}
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */

static inline uint8 Dem_FrameLimit(uint32 dtc)
{
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        return (uint8)(Dem_RecordStart(dtc + 1u) - Dem_RecordStart(dtc));
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    return Aosar_DemFreezeLimits[dtc];
#else
    (void)dtc;
    return 1u;
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
}

/* Adjacent boundaries are equal for a DTC without readers. */
static inline uint32 Dem_FrameOffset(uint32 dtc)
{
    const uint32 row = Dem_FrameStart(dtc);
    return (row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT))
               ? Aosar_DemFreezeElements[row].Offset
               : (AOSAR_DEM_FREEZE_BYTES);
}

/* Configuration validation proves equal widths and no gaps.
 * Unconfigured DTCs occupy no bytes and can have a zero limit. */
static inline uint32 Dem_FrameWidth(uint32 dtc, uint32 reserved)
{
    const uint32 limit = Dem_FrameLimit(dtc);
    return (limit > 1u) ? (reserved / limit) : reserved;
}

/**
 * @brief Capture triggered records before any immediate write.
 * @param[in] dtc Admitted DTC index with a capture request.
 * @param[in] api Service processing the reports, for runtime errors.
 * @note Calls the configured readers synchronously in the serial task.
 */
void Dem_Capture(uint32 dtc, uint8 api);

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
/**
 * @brief Return the unconsumed candidate for a serialized save.
 * @param[in] event Validated event index.
 * @return Frame bytes or NULL_PTR for an empty row.
 */
const uint8 *Dem_CandidateData(uint32 event);

/**
 * @brief Recover one occupied row after validating the complete image.
 * @param[in] event Validated event index.
 * @param[in] data Candidate bytes in configured element order.
 * @param[in] width Validated single-frame length.
 */
void Dem_RestoreCandidate(uint32 event, const uint8 *data, uint32 width);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

/**
 * @brief Test the client lock independently of the current selection.
 * @param[in] dtc Valid DTC index, unique across memories.
 * @return TRUE if the records are protected.
 */
boolean Dem_RecordLocked(uint32 dtc);

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_NVM_EXTERNAL_BYTES)
/**
 * @brief Identify records kept only for a reader after aging.
 * @param[in] dtc Valid DTC index.
 * @return TRUE if the old samples must not enter an NvM image.
 */
boolean Dem_RecordsRetired(uint32 dtc);
#endif /* Freeze frames or persistent extended data */

/** @brief Invalidate client zero's DTC filter at initialization. */
void Dem_ResetDtcFilter(void);

/** @brief Independent maxima across members sampled once per DTC read. */
typedef struct
{
    boolean Valid; /**< At least one current sample is available. */
    sint8 Current; /**< Signed maximum when Valid is TRUE. */
#ifdef AOSAR_DEM_FDC_MAXIMA
    uint8 CycleMax; /**< Highest member peak in its current cycle. */
    uint8 ClearMax; /**< Highest member peak since clear. */
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
} Dem_DtcFdcType;

#ifdef AOSAR_DEM_FDC_MAXIMA
/**
 * @brief Accumulate one successful FDC observation.
 * @param[in] index Valid event index.
 * @param[in] value Scaled event counter.
 */
void Dem_ObserveFdc(uint32 index, sint8 value);
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */

/**
 * @brief Obtain the highest available signed counter across a DTC.
 * @param[in] dtc Valid DTC index.
 * @return Combined counter and optional peaks.
 */
Dem_DtcFdcType Dem_DtcFdc(uint32 dtc);

/**
 * @brief Calculate the status shared by selected and filtered DTC reads.
 * @param[in] dtc Validated DTC index.
 * @param[out] status Available combined bits, zero without a mapping.
 * @return TRUE if at least one event is assigned.
 */
boolean Dem_DtcStatus(uint32 dtc, uint8 *status);

#if defined(AOSAR_DEM_DTC_SUPPRESSION) || \
    defined(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) || \
    defined(AOSAR_DEM_EVENT_AVAILABILITY)
#define DEM_HAS_HIDDEN_DTCS
/**
 * @brief Check diagnostic visibility without affecting event processing.
 * @param[in] dtc Valid DTC table index in any origin.
 * @return TRUE for an explicit suppression or an unavailable code.
 */
boolean Dem_DtcSuppressed(uint32 dtc);
#endif /* Explicit suppression or static unavailability */

/**
 * @brief Check the active client.
 * @param[in] api Service ID for diagnostics.
 * @param[in] client Host client zero.
 * @retval TRUE Valid client after initialization.
 * @retval FALSE Invalid client or phase with DET off.
 * @note DET stops the host on an invalid client or phase.
 */
boolean Dem_Client(uint8 api, uint8 client);

/**
 * @brief Check whether DTC setting blocks a new request.
 * @param[in] index Valid event table index.
 * @return TRUE for a mapped event in a disabled memory.
 */
boolean Dem_SettingBlocked(uint32 index);

/**
 * @brief Resolve a configured destination.
 * @param[in] origin Primary or user memory.
 * @return Memory index or the memory count for an unknown origin.
 */
uint32 Dem_Memory(Dem_DTCOriginType origin);

/**
 * @brief Get unmasked readiness and failure bits during admission.
 * @param[in] dtc Mapped DTC index in the current batch.
 * @return Combined UDS history excluding automatic lamp requests.
 */
uint8 Dem_EntryStatus(uint32 dtc);

/**
 * @brief Reset occupancy and overflow.
 * @param[in] memory Valid destination index.
 */
void Dem_ClearMemory(uint32 memory);

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
/**
 * @brief Ask one event callback for permission.
 * @param[in] binding Valid index in the clear permission table.
 * @return FALSE only for a successful veto.
 */
boolean Dem_ClearAllowed(uint32 binding);

/**
 * @brief Check the decisions collected for the current request.
 * @param[in] dtc Valid DTC table index.
 * @return TRUE if any member denied the clear.
 */
boolean Dem_ClearDenied(uint32 dtc);

/**
 * @brief Remove permitted entries of a group with at least one veto.
 * @param[in] memory Selected destination index.
 */
void Dem_ClearPermittedEntries(uint32 memory);
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

/**
 * @brief Release one code without resetting overflow.
 * @param[in] dtc Valid DTC index.
 */
void Dem_FreeEntry(uint32 dtc);

/**
 * @brief Query current membership.
 * @param[in] dtc Valid DTC index.
 * @retval TRUE The DTC owns a slot.
 * @retval FALSE The DTC is absent from its destination.
 */
boolean Dem_Stored(uint32 dtc);

#ifdef AOSAR_DEM_CYCLE_COUNTERS
/**
 * @brief Locate counters until the next change of entry order.
 * @param[in] dtc Valid DTC index.
 * @return Live slot counters or NULL_PTR for a nonresident DTC.
 */
Dem_CycleCountsType *Dem_CycleCounts(uint32 dtc);
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

#ifdef AOSAR_DEM_OCCURRENCE
/**
 * @brief Read the live occurrence counter of a mapped DTC.
 * @param[in] dtc Valid DTC index.
 * @return Count from one to 255 or zero if absent.
 */
uint8 Dem_Occurrence(uint32 dtc);

/**
 * @brief Count eligible combined TF edges in the current batch.
 * @param[in] dtc Valid DTC index undergoing admission.
 * @return Saturated increment for a resident entry.
 */
uint8 Dem_OccurrenceRises(uint32 dtc);
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
/**
 * @brief Read the current overflow flag without a client selection.
 * @param[in] memory Valid memory index.
 * @return Sticky overflow state of the destination.
 */
boolean Dem_Overflow(uint32 memory);
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

/**
 * @brief Try to allocate one slot in the configured destination.
 * @param[in] dtc Mapped DTC index.
 * @param[in] triggers Rising UDS bits. Only TF refreshes the entry order.
 * @param[in] api Service processing the request, for reader diagnostics.
 * @note At capacity, latch overflow and either displace the eligible
 *       victim or leave all entries intact. Serialize with status updates.
 *       A new admission can synchronously request first storage.
 */
void Dem_StoreEntry(uint32 dtc, uint8 triggers, uint8 api);

/**
 * @brief Retire the status of a displaced DTC and all its members.
 * @param[in] dtc Resident DTC index.
 */
void Dem_Displace(uint32 dtc);

#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
/**
 * @brief Identify the last release of a nonresident saved key.
 * @param[in] dtc Mapped DTC index absent from its RAM destination.
 * @return TRUE for displacement and FALSE after aging or clear.
 */
boolean Dem_WasDisplaced(uint32 dtc);

/**
 * @brief Apply first storage before admitting the next competing code.
 * @param[in] dtc Newly allocated DTC index.
 * @param[in] victim Displaced DTC index or the DTC count for a free slot.
 * @param[in] api Service processing the admission.
 * @note During scheduled admission, consume the selected aging update
 *       and write synchronously. Failure rolls back the image only.
 *       The new entry remains in RAM for shutdown.
 */
void Dem_FirstEntry(uint32 dtc, uint32 victim, uint8 api);
#endif /* Ordered entries with first storage */

#ifdef AOSAR_NATIVE_DEM_NVM
/** @brief Reconcile live monitors and infer entries only for DMC v2-v5. */
void Dem_RestoreEntries(void);

/** @brief Seed primary occurrence ranks from restored combined history. */
void Dem_RestoreOrder(void);
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
/**
 * @brief Replace the live words of a mapped DTC before notification.
 * @param[in] event Validated event index.
 * @param[in] words Two monitor words or NULL_PTR for a standard report.
 */
void Dem_ReportWords(uint32 event, const Dem_MonitorDataType *words);
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

/* Mappings follow the strictly ascending event table. Return the DTC
 * count for an unmapped event. */
static inline uint32 Dem_EventDtc(uint32 event)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_EVENT_DTC_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[mid];
        if (link->EventIndex == event) {
            return link->DtcIndex;
        }
        if (link->EventIndex < event) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return AOSAR_DEM_DTC_COUNT;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_DEM_DTC_AGING_COUNT
/* Apply the generated C boolean without reinterpreting it in #if. */
static inline uint8 Dem_PolicyBit(boolean enabled, uint8 bit)
{
    return enabled ? bit : 0u;
}

/* Stable DMC phase bytes, including for a RAM-only aging policy. */
#define DEM_AGE_EMPTY   0u
#define DEM_AGE_WAITING 1u
#define DEM_AGE_PASSED  2u
#define DEM_AGE_REMOVED 3u
typedef struct
{
    uint8 Phase; /**< Empty, awaiting a pass, passed or aged. */
    uint8 Count; /**< Completed qualifying cycles, up to the threshold. */
} Dem_AgingType;

/* Sorted DTC indices. The row count denotes a DTC without aging. */
static inline uint32 Dem_AgingIndex(uint32 dtc)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_DTC_AGING_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const uint32 key = Aosar_DemAgingDtcs[mid].DtcIndex;
        if (key == dtc) {
            return mid;
        }
        if (key < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return AOSAR_DEM_DTC_AGING_COUNT;
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
typedef struct
{
    uint8 Failures; /**< Saturates at the per-binding activation threshold. */
    uint8 Healing;  /**< Completed recovery cycles while active. */
} Dem_LampType;

/* Find the first binding for an event or the start of the next group. */
static inline uint32 Dem_FirstLamp(uint32 index)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_INDICATOR_LINK_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemIndicatorBindings[mid].EventIndex < index) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}

static inline boolean Dem_LampOf(uint32 slot, uint32 index)
{
    return (slot < (AOSAR_DEM_INDICATOR_LINK_COUNT)) &&
           (Aosar_DemIndicatorBindings[slot].EventIndex == index);
}

/* SWS_Dem_01233 applies only when all bindings heal on a pass. */
static inline boolean Dem_HealOnPass(uint32 index)
{
    for (uint32 i = Dem_FirstLamp(index); Dem_LampOf(i, index); ++i) {
        if (Aosar_DemIndicatorBindings[i].HealingThreshold != 0u) {
            return FALSE;
        }
    }
    return TRUE;
}
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

#ifdef AOSAR_NATIVE_DEM_NVM
/* Owned by Dem_Status. Only startup and shutdown may transfer full history. */
extern Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
#ifdef AOSAR_DEM_DTC_AGING_COUNT
extern Dem_AgingType Dem_Aging[AOSAR_DEM_DTC_AGING_COUNT];
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
extern Dem_LampType Dem_Lamps[AOSAR_DEM_INDICATOR_LINK_COUNT];
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
extern boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
extern boolean Dem_Occurred[AOSAR_DEM_DTC_IMMEDIATE_COUNT];
#endif /* First-occurrence flags in DMC v3 through v5 */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
/**
 * @brief Queue an initialization for a bound monitor.
 * @param[in] index Valid event table index.
 * @param[in] reason Cycle restart or full clear of the event.
 */
void Dem_RequestMonitorInit(uint32 index, Dem_InitMonitorReasonType reason);

/** @brief Deliver the highest priority reason once per bound monitor. */
void Dem_DispatchMonitorInit(void);
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */

#ifdef DEM_UDS_NOTIFY
/**
 * @brief Notify bound listeners if the published event byte changed.
 * @param[in] index Valid event table index.
 * @param[in] before Previous event status including automatic WIR.
 * @param[in] after New event status including automatic WIR.
 */
void Dem_NotifyUds(uint32 index, Dem_UdsStatusByteType before,
                   Dem_UdsStatusByteType after);
#endif /* defined(DEM_UDS_NOTIFY) */

#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
/**
 * @brief Notify bound members after capture of the entry has finished.
 * @param[in] dtc Valid DTC index with new or updated records.
 */
void Dem_NotifyData(uint32 dtc);
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */

#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
/**
 * @brief Notify listeners for one phase of the accepted clear.
 * @param[in] start TRUE before clearing, FALSE after monitor initialization.
 * @param[in] dtc Selected DTC index or the DTC count for the all-DTC group.
 * @param[in] memory Selected event memory index.
 */
void Dem_NotifyClear(boolean start, uint32 dtc, uint32 memory);
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */

#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
/**
 * @brief Notify the primary memory listeners in binding order.
 * @param[in] code UDS DTC value, independent of client selection.
 * @param[in] before Previous unmasked combined status.
 * @param[in] after Current unmasked combined status.
 */
void Dem_NotifyDtc(uint32 code, Dem_UdsStatusByteType before,
                   Dem_UdsStatusByteType after);
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */

/** @brief Start with default UDS state and no deferred work. */
void Dem_StatusPreInit(void);

/**
 * @brief Resolve the latest qualified report against committed history.
 * @param[in] index Valid event table index.
 * @return Reported status including early reports. An explicit monitor
 *         reset does not change this view of UDS history.
 */
Dem_MonitorStatusType Dem_ReportedMonitor(uint32 index);

/**
 * @brief Finish reports before a queued restart or clear.
 * @param[in] api Service processing the reports, for runtime errors.
 */
void Dem_ProcessStatus(uint8 api);

/**
 * @brief Fold a qualified report into the active cycle.
 * @param[in] index Valid event table index.
 * @param[in] failed TRUE on a failed result.
 * @retval TRUE The monitor is failed, including a suppressed recovery.
 * @retval FALSE The monitor has passed.
 */
boolean Dem_Record(uint32 index, boolean failed);

#ifdef AOSAR_NATIVE_DEM_DTC
/**
 * @brief Latch a storage threshold crossing until scheduled processing.
 * @param[in] index Valid event table index.
 */
void Dem_FdcReached(uint32 index);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

/**
 * @brief Return debounce progress to the initial value without a report.
 * @param[in] index Valid event table index.
 */
void Dem_ClearProgress(uint32 index);

/**
 * @brief Apply a queued event reset before new debounce work.
 * @param[in] index Valid event table index.
 */
void Dem_ApplyResetProgress(uint32 index);

/**
 * @brief Reset debounce progress and mark the monitor untested.
 * @param[in] index Valid event table index.
 * @param[in] clearFailure TRUE for a reset or clear, FALSE for a cycle start.
 */
void Dem_ResetMonitor(uint32 index, boolean clearFailure);

/**
 * @brief Report a development error when enabled.
 * @param[in] api Service ID.
 * @param[in] error Development error code.
 */
void Dem_Error(uint8 api, uint8 error);

/**
 * @brief Check access before reading or accepting deferred work.
 * @param[in] api Service ID.
 * @param[in] early TRUE permits calls after PreInit.
 * @retval TRUE The operation is permitted.
 * @retval FALSE Uninitialized or frozen for storage retry.
 */
boolean Dem_Ready(uint8 api, boolean early);

#endif /* DEM_STATUS_H */

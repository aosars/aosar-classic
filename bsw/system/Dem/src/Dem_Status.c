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
#include "Rte_Dem_Type.h"
#include "Std_Types.h"
#ifdef AOSAR_NATIVE_DEM_DTC
#include "Aosar_DemDtc_Cfg.h"
#include "Dem_StatusConfig.h"
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef DEM_HAS_IMMEDIATE
#include "Dem_Storage.h"
#endif /* defined(DEM_HAS_IMMEDIATE) */
#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
#include "Dem_Externals.h"
#include "Det.h"

#include <stddef.h>
#endif /* External readers */

/* Stored samples need the restored TF edge even without ordered slots. */
#if defined(AOSAR_DEM_NVM_ENTRY_COUNT) || \
    (defined(AOSAR_NATIVE_DEM_NVM) && \
     (defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
      defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)))
#define DEM_RECONCILE_RISE
#endif /* Ordered entries or snapshots with stored status */

#if defined(AOSAR_DEM_OCCURRENCE) || \
    defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) || \
    defined(AOSAR_DEM_FREEZE_MULTIPLE) || \
    defined(AOSAR_DEM_FREEZE_RECORD_COUNT) || \
    (defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && defined(DEM_RECONCILE_RISE))
#define DEM_COUNT_RISES
#endif /* Occurrences or repeated TF capture */

/* One deferred update per event. Keep both the failure edge and the
 * last result. A fail followed by a pass still counts as a failed trip. */
typedef struct
{
    boolean Failed;  /**< At least one failure in this batch. */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    boolean StoreFailed; /**< At least one failure eligible for storage. */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    boolean Passed;  /**< Last qualified result was passed. */
    boolean Reset;   /**< Clear TF before later results, without a pass. */
    boolean ResetProgress; /**< Still to reset before the next step or tick. */
    uint8 Threshold; /**< Last requested threshold, zero if unchanged. */
    uint8 Limit;     /**< Lowest requested threshold for preexisting trips. */
    uint8 FailureLimit; /**< Lowest threshold since the first new failure. */
    boolean Original; /**< First failure preceded the first threshold change. */
    uint8 Indicator;  /**< Zero unchanged, one off, two on. */
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    boolean Toggle; /**< Last request differs from the committed state. */
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef DEM_RECONCILE_RISE
#ifdef DEM_COUNT_RISES
    uint8 AfterPass; /**< Early rises after this member first passed. */
#endif               /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_OCCURRENCE
    uint8 SinceFailure;       /**< Early rises from its first failure onward. */
#endif                        /* defined(AOSAR_DEM_OCCURRENCE) */
    boolean PassedBeforeRise; /**< Passed before the last early TF rise. */
#endif                        /* defined(DEM_RECONCILE_RISE) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    boolean Healed;   /**< A qualified pass preceded the final failure. */
    boolean Repeated; /**< That pass came between two failures. */
#endif                /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    boolean EarlyPass; /**< Pass before the first queued failure. */
    uint8 FirstRise;   /**< Provisional rise of the first failure, one-based. */
    boolean EarlyRecovery; /**< Pass after a queued failure. */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    uint8 RecoveryLimit; /**< Failure limit at the first recovery. */
    uint8 PassLimit;     /**< Lowest threshold before the first early pass. */
#endif                   /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif                   /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    uint8
        Triggers; /**< Transitions owned by this member, before DTC filtering. */
#ifdef DEM_COUNT_RISES
    uint8 Rise; /**< First TF edge caused by this event in the batch. */
#endif          /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    uint16 Failure; /**< Position of the member's first qualified failure. */
#endif              /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif              /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
} Dem_UpdateType;

#ifdef AOSAR_NATIVE_DEM_DTC
typedef enum
{
    DEM_CLEAR_IDLE,      /**< Selection may be replaced. */
    DEM_CLEAR_REQUESTED, /**< Clear on the next scheduled update. */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    DEM_CLEAR_REFUSED, /**< All selected DTCs were denied. */
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
    DEM_CLEAR_DONE       /**< Keep the result until the client polls. */
} Dem_ClearStateType;

typedef struct
{
    Std_ReturnType Result; /**< E_NOT_OK if the host client has no selection. */
    uint32 Memory;         /**< Valid for an accepted selection. */
    uint32 Dtc;            /**< Table index or the DTC count for all codes. */
    Dem_ClearStateType Clear; /**< Only client zero can request or poll. */
    uint8 Extended;           /**< Requested number, including wildcards. */
    uint8 NextRecord;         /**< Lower bound, zero before record selection. */
    uint8 Frame;       /**< Selected number, independent of extended records. */
    uint16 NextFrame;  /**< One-based slot, zero before selection, up to 256. */
    uint16 FilterDtc;  /**< Primary filter index, DTC count at end. */
    uint16 FilterNext; /**< One-based record slot, zero without a filter. */
    uint32 Locked;     /**< DTC index, independent of reselection. */
    boolean Resident;  /**< Entry existed when the lock was acquired. */
    boolean Retired;   /**< Keep aged samples only for the reader. */
} Dem_SelectionType;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_NATIVE_DEM_DTC
/* One pending request per DTC. Bidirectional links let a new failure
 * move a request to the tail without scanning unrelated codes. */
typedef struct
{
    uint16 Prev;  /**< One-based DTC index, zero at the head. */
    uint16 Next;  /**< One-based DTC index, zero at the tail. */
    uint8 Flags;  /**< Trigger and pass information for this update. */
    uint8 Before; /**< Member status union before applying the reports. */
    uint8 After;  /**< Member status union after applying the reports. */
#ifdef DEM_COUNT_RISES
    uint8 Rises; /**< Combined TF edges, capped before admission. */
#if defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && defined(DEM_RECONCILE_RISE)
    uint8 Provisional; /**< TF count before restoring the member states. */
#endif                 /* Prestorage with restored status */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    uint16
        Failures; /**< Qualified reports, including repeated member failures. */
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    boolean BlockedCycleEdge; /**< The first failure could not store TFTOC. */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#endif            /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif            /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_OCCURRENCE
    uint8 ConfirmedRises; /**< Suffix starting at confirmation. */
#endif                    /* defined(AOSAR_DEM_OCCURRENCE) */
#if defined(AOSAR_DEM_OCCURRENCE) || \
    (defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
     defined(AOSAR_DEM_FREEZE_RECORD_COUNT))
    boolean Confirming; /**< A member reached its threshold this batch. */
#endif                  /* Confirmation tracking */
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    boolean Displaced; /**< Last release was an eviction, across batches. */
#endif                 /* Ordered entries with first storage */
} Dem_TripType;

#define DEM_TRIP_FDC   0x01u
#define DEM_TRIP_FAIL  0x02u
#define DEM_TRIP_LIMIT 0x04u
#define DEM_TRIP_PASS  0x08u
#define DEM_TRIP_RISE  0x10u
#define DEM_TRIP_RESET 0x80u
#ifdef AOSAR_DEM_CYCLE_COUNTERS
#define DEM_TRIP_END 0x40u
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
#define DEM_TRIP_AFTER_FDC 0x20u
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
/* A restored entry starts at one or higher. Only the last 254 TF
 * edges can affect its saturated count, regardless of report volume. */
#define DEM_LIMIT_EDGES 254u
typedef struct
{
    uint8 Values[DEM_LIMIT_EDGES]; /**< Effective minimum at each edge. */
    uint8 Next; /**< Next circular write position before Init. */
} Dem_LimitsType;
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
/* Resolve application symbols only when linking Dem. Keep the two
 * DATA_FNC_NORMAL signatures in distinct typed arrays. */
#if defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) || \
    defined(AOSAR_DEM_FREEZE_MONITOR_COUNT)
#define DEM_MONITOR_READERS
typedef Std_ReturnType (*Dem_MonitorReaderType)(uint8 *buffer,
                                               Dem_MonitorDataType word);
#endif /* Monitor readers */
#ifndef DEM_PLAIN_READERS
#ifdef AOSAR_DEM_EXTERNAL_READER_COUNT
#define DEM_PLAIN_READERS (AOSAR_DEM_EXTERNAL_READER_COUNT)
#else
#define DEM_PLAIN_READERS 0u
#endif /* External readers */
#endif /* No external monitor readers */
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
#define DEM_PLAIN_FRAMES \
    ((AOSAR_DEM_FREEZE_ELEMENT_COUNT) - (AOSAR_DEM_FREEZE_MONITOR_COUNT))
#elif defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT)
#define DEM_PLAIN_FRAMES (AOSAR_DEM_FREEZE_ELEMENT_COUNT)
#else
#define DEM_PLAIN_FRAMES 0u
#endif /* Frame readers */
#if ((DEM_PLAIN_FRAMES) > 0u) || ((DEM_PLAIN_READERS) > 0u)
typedef Std_ReturnType (*Dem_DataReaderType)(uint8 *buffer);
#endif /* Ordinary readers */

#define DEM_START_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"

#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
static const Dem_MonitorReaderType Dem_MonitorReaders[] =
    AOSAR_DEM_EXTERNAL_MONITOR_READERS;
_Static_assert(DEM_TABLE_LENGTH(Dem_MonitorReaders) ==
                   (AOSAR_DEM_EXTERNAL_MONITOR_COUNT),
               "Invalid Dem monitor reader callbacks");
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
#if (DEM_PLAIN_READERS) > 0u
static const Dem_DataReaderType Dem_ExternalReaders[] =
    AOSAR_DEM_EXTERNAL_READERS;
_Static_assert(DEM_TABLE_LENGTH(Dem_ExternalReaders) == DEM_PLAIN_READERS,
               "Invalid Dem external reader count");
#endif /* Ordinary external readers */
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
static const Dem_MonitorReaderType Dem_FrameMonitorReaders[] =
    AOSAR_DEM_FREEZE_MONITOR_READERS;
_Static_assert(DEM_TABLE_LENGTH(Dem_FrameMonitorReaders) ==
                   (AOSAR_DEM_FREEZE_MONITOR_COUNT),
               "Invalid Dem monitor frame callbacks");
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
#if (DEM_PLAIN_FRAMES) > 0u
static const Dem_DataReaderType Dem_FrameReaders[] = AOSAR_DEM_FREEZE_READERS;
_Static_assert(DEM_TABLE_LENGTH(Dem_FrameReaders) == DEM_PLAIN_FRAMES,
               "Invalid Dem freeze frame reader count");
#endif /* Ordinary frame readers */
#define DEM_STOP_SEC_CONST_UNSPECIFIED
#include "Dem_MemMap.h"
#endif /* External readers */

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#ifdef AOSAR_NATIVE_DEM_NVM
Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#else
static Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
static boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
#ifdef AOSAR_NATIVE_DEM_NVM
Dem_AgingType Dem_Aging[AOSAR_DEM_DTC_AGING_COUNT];
#else
static Dem_AgingType Dem_Aging[AOSAR_DEM_DTC_AGING_COUNT];
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
#ifdef AOSAR_NATIVE_DEM_NVM
Dem_LampType Dem_Lamps[AOSAR_DEM_INDICATOR_LINK_COUNT];
#else
static Dem_LampType Dem_Lamps[AOSAR_DEM_INDICATOR_LINK_COUNT];
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
boolean Dem_Occurred[AOSAR_DEM_DTC_IMMEDIATE_COUNT];
#endif /* First-occurrence flags in DMC v3 through v5 */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
/* Live per-DTC state, never part of the permanent event memory image. */
static Dem_MonitorDataType Dem_Words[AOSAR_DEM_MONITOR_DATA_COUNT][2];
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
static uint16 Dem_WordOwner[AOSAR_DEM_MONITOR_DATA_COUNT];
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef DEM_MONITOR_READERS
/* The first report for each trigger owns its word until admission. */
static Dem_MonitorDataType Dem_FdcWord[AOSAR_DEM_MONITOR_DATA_COUNT];
static Dem_MonitorDataType Dem_PendingWord[AOSAR_DEM_MONITOR_DATA_COUNT];
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
static Dem_MonitorDataType Dem_TimerWord[AOSAR_DEM_EVENT_COUNT];
#endif /* Timer classes */
#endif /* defined(DEM_MONITOR_READERS) */
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
static Dem_UpdateType Dem_Pending[AOSAR_DEM_EVENT_COUNT];
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
static uint32 Dem_StorageConditions;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
/* The cycle count means idle, even with cycle ID 255 in use. */
static uint32 Dem_Restart;
#ifdef AOSAR_NATIVE_DEM_DTC
static Dem_SelectionType Dem_Selected;
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
/* One bit per code. Collect all member decisions before deleting anything. */
static uint8 Dem_Denied[((AOSAR_DEM_DTC_COUNT) + 7UL) / 8UL];
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_DTC_SUPPRESSION
/* One volatile bit per configured DTC, independent of residency. */
static uint8 Dem_Hidden[((AOSAR_DEM_DTC_COUNT) + 7UL) / 8UL];
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
/* DTC indices keep samples with their owners across slot compaction. */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
uint8 Dem_FrameData[AOSAR_DEM_FREEZE_BYTES];
uint8 Dem_FrameCount[AOSAR_DEM_DTC_COUNT];
#else
static uint8 Dem_FrameData[AOSAR_DEM_FREEZE_BYTES];
static uint8 Dem_FrameCount[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
boolean Dem_FramePresent[AOSAR_DEM_FREEZE_RECORD_COUNT];
#else
static boolean Dem_FramePresent[AOSAR_DEM_FREEZE_RECORD_COUNT];
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef DEM_FRAME_FDC
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
boolean Dem_FdcCaptured[AOSAR_DEM_DTC_COUNT];
#else
static boolean Dem_FdcCaptured[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#endif /* defined(DEM_FRAME_FDC) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
/* Keep candidates separate from committed records and the NvM mirror.
 * Only the owning event may supply data for a combined code. */
typedef struct
{
    uint16 Owner;    /**< Event index plus one. Zero denotes a free slot. */
    uint16 Dtc;      /**< Mapped DTC index while the slot is occupied. */
    boolean Expired; /**< Release after an earlier capture in this batch. */
    uint8 Allowed;   /**< Triggers still eligible after a falling TF. */
    uint8 Data[AOSAR_DEM_PRESTORE_WIDTH]; /**< One frame in element order. */
} Dem_PrestoreType;
static Dem_PrestoreType Dem_Prestored[AOSAR_DEM_PRESTORE_SLOTS];
#ifdef DEM_RECONCILE_RISE
/* A restored failure can invalidate any prefix of the 255 early rises.
 * Keep one bit per position only for events eligible for prestorage. */
static uint8 Dem_EarlyEdges[AOSAR_DEM_PRESTORE_EVENT_COUNT][32];
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
/* Resolve confirmation in first request order after restoring thresholds. */
static uint16 Dem_EarlyMembers[AOSAR_DEM_EVENT_DTC_COUNT];
static uint32 Dem_EarlyMemberCount;
#endif                       /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif                       /* defined(DEM_RECONCILE_RISE) */
#endif                       /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
static uint32 Dem_Capturing; /* One-based DTC during a reader call. */
#endif                       /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
uint8 Dem_ExternalData[AOSAR_DEM_EXTERNAL_BYTES];
boolean Dem_ExternalPresent[AOSAR_DEM_EXTERNAL_RECORD_COUNT];
boolean Dem_ExternalFdc[AOSAR_DEM_DTC_COUNT];
#else
static uint8 Dem_ExternalData[AOSAR_DEM_EXTERNAL_BYTES];
static boolean Dem_ExternalPresent[AOSAR_DEM_EXTERNAL_RECORD_COUNT];
static boolean Dem_ExternalFdc[AOSAR_DEM_DTC_COUNT];
#endif                           /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
static uint32 Dem_ReadingRecord; /* One-based row during a reader call. */
#endif                           /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
/* The serial task processes only one entry at a time. */
static boolean Dem_DataUpdated;
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
/* Serialized reports update the live TF count until pass or clear.
 * Only the request list and status snapshots expire in each main call. */
static uint16 Dem_FailedMembers[AOSAR_DEM_DTC_COUNT];
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
/* Zero means all members have been disabled. A code without any
 * event has no runtime switch and retains its configured visibility. */
static uint16 Dem_AvailableMembers[AOSAR_DEM_DTC_COUNT];
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
static Dem_TripType Dem_Trips[AOSAR_DEM_DTC_COUNT];
static uint16 Dem_FirstTrip;
static uint16 Dem_LastTrip;
#ifdef DEM_RECONCILE_RISE
static boolean Dem_AwaitingHistory;
#endif /* defined(DEM_RECONCILE_RISE) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
/* While waiting for history, keep at most two positions per mapped
 * code, its first request and its latest possible rise. Only the
 * occupied prefix is read. Init consumes it once before normal use. */
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
/* One row per adaptable CDTC member in mapping order. Rises limits
 * reads to positions written since PreInit, even after wraparound. */
static Dem_LimitsType Dem_EarlyLimits[DEM_LIMIT_ROWS];
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
static uint32 Dem_EarlyCount;
static uint16 Dem_EarlyOrder[2u * (AOSAR_DEM_EVENT_DTC_COUNT)];
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
static void Dem_DropFrames(uint32 dtc)
{
    Dem_FrameCount[dtc] = 0u;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    const uint32 end = Dem_RecordStart(dtc + 1u);
    for (uint32 i = Dem_RecordStart(dtc); i < end; ++i) {
        Dem_FramePresent[i] = FALSE;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
/* The gate belongs to the operation cycle, not the entry. */
static void Dem_DropExternal(uint32 dtc)
{
    const uint32 end = Dem_ExternalStart(dtc + 1u);
    for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
        Dem_ExternalPresent[i] = FALSE;
    }
}
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

#ifdef AOSAR_NATIVE_DEM_DTC
boolean Dem_RecordLocked(uint32 dtc)
{
    return Dem_Selected.Locked == dtc;
}

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_NVM_EXTERNAL_BYTES)
boolean Dem_RecordsRetired(uint32 dtc)
{
    return Dem_RecordLocked(dtc) && Dem_Selected.Retired;
}
#endif /* Freeze frames or persistent extended data */

static void Dem_DropRecords(uint32 dtc)
{
#if !defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) && \
    !defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
    (void)dtc;
#endif /* No stored samples */
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    Dem_DropFrames(dtc);
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    Dem_DropExternal(dtc);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
static uint32 Dem_WordSlot(uint32 dtc)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_MONITOR_DATA_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        const uint32 index = Aosar_DemMonitorDataIndices[mid];
        const uint32 key = Aosar_DemEventDtcs[index].DtcIndex;
        if (key == dtc) {
            return mid;
        }
        if (key < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return AOSAR_DEM_MONITOR_DATA_COUNT;
}

void Dem_ReportWords(uint32 event, const Dem_MonitorDataType *words)
{
    const uint32 slot = Dem_WordSlot(Dem_EventDtc(event));
    if (slot < (AOSAR_DEM_MONITOR_DATA_COUNT)) {
        /* SWS_Dem_01331. Standard reports carry no monitor data. */
        Dem_Words[slot][0] = (words != NULL_PTR) ? words[0] : 0u;
        Dem_Words[slot][1] = (words != NULL_PTR) ? words[1] : 0u;
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
        Dem_WordOwner[slot] = (words != NULL_PTR) ? (uint16)(event + 1u) : 0u;
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#if defined(DEM_MONITOR_READERS) && ((AOSAR_DEM_TIME_CLASS_COUNT) > 0u)
        /* A sibling can report before this timer crosses its threshold. */
        if (Aosar_DemEvents[event].Algorithm == AOSAR_DEM_TIME_BASED) {
            Dem_TimerWord[event] = Dem_Words[slot][0];
        }
#endif /* Monitor readers and timer classes */
    }
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
boolean Dem_Available(uint32 index)
{
    return !Dem_History[index].Unavailable;
}

static void Dem_InitAvailability(void)
{
#ifdef AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT); ++i) {
        const uint32 event = Aosar_DemInitialUnavailableIndices[i];
        Dem_History[event].Bits = 0u;
        Dem_History[event].Unavailable = TRUE;
        Dem_ResetMonitor(event, TRUE);
    }
#endif /* defined(AOSAR_DEM_INITIAL_UNAVAILABLE_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        Dem_AvailableMembers[i] = 1u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        Dem_AvailableMembers[Aosar_DemEventDtcs[i].DtcIndex] = 0u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (Dem_Available(link->EventIndex)) {
            ++Dem_AvailableMembers[link->DtcIndex];
        }
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
}
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

void Dem_StatusPreInit(void)
{
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    Dem_StorageConditions = AOSAR_DEM_STORAGE_INITIAL_MASK;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_MONITOR_DATA_COUNT); ++i) {
        Dem_Words[i][0] = 0u;
        Dem_Words[i][1] = 0u;
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
        Dem_WordOwner[i] = 0u;
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        Dem_Prestored[i].Owner = 0u;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
    Dem_Restart = AOSAR_DEM_CYCLE_COUNT;
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_Qualified[i] = FALSE;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_History[i] = (Dem_HistoryType){ .Bits = DEM_INITIAL_UDS };
        Dem_History[i].Threshold =
            Aosar_DemEventCycles[i].ConfirmationThreshold;
        Dem_Pending[i] = (Dem_UpdateType){ 0 };
    }
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    Dem_InitAvailability();
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        Dem_Aging[i] = (Dem_AgingType){ 0u };
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INDICATOR_LINK_COUNT); ++i) {
        Dem_Lamps[i] = (Dem_LampType){ 0u };
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_FirstTrip = 0u;
    Dem_LastTrip = 0u;
#ifdef DEM_RECONCILE_RISE
    Dem_AwaitingHistory = TRUE;
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_EVENT_COUNT); ++i) {
        for (uint32 j = 0u; j < 32u; ++j) {
            Dem_EarlyEdges[i][j] = 0u;
        }
    }
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    Dem_EarlyMemberCount = 0u;
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#endif /* defined(DEM_RECONCILE_RISE) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
    for (uint32 i = 0u; i < DEM_LIMIT_ROWS; ++i) {
        Dem_EarlyLimits[i].Next = 0u;
    }
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
    Dem_EarlyCount = 0u;
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
        Dem_DropFrames(i);
#ifdef DEM_FRAME_FDC
        Dem_FdcCaptured[i] = FALSE;
#endif /* defined(DEM_FRAME_FDC) */
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
        Dem_DropExternal(i);
        Dem_ExternalFdc[i] = FALSE;
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
        Dem_FailedMembers[i] = 0u;
        Dem_Trips[i] = (Dem_TripType){ 0u };
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        Dem_ClearMemory(i);
    }
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    for (uint32 i = 0u; i < sizeof(Dem_Hidden); ++i) {
        Dem_Hidden[i] = 0u;
    }
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    Dem_Selected.Locked = AOSAR_DEM_DTC_COUNT;
    Dem_Selected.Result = E_NOT_OK;
    Dem_Selected.NextRecord = 0u;
    Dem_Selected.NextFrame = 0u;
    Dem_Selected.FilterNext = 0u;
    Dem_ResetDtcFilter();
    Dem_Selected.Clear = DEM_CLEAR_IDLE;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_Occurred[i] = FALSE;
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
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

static boolean Dem_AllowsPass(uint32 index)
{
    return Aosar_DemEventCycles[index].Recoverable ||
           ((Dem_History[index].Bits & DEM_UDS_STATUS_TFTOC) == 0u);
}

Dem_MonitorStatusType Dem_ReportedMonitor(uint32 index)
{
    const Dem_UpdateType *update = &Dem_Pending[index];
    if (update->Passed && Dem_AllowsPass(index)) {
        return 0u;
    }
    if (update->Failed) {
        return DEM_MONITOR_STATUS_TF;
    }
    return update->Reset ? DEM_MONITOR_STATUS_TNCTOC : Dem_Monitor(index);
}

static uint32 Dem_Event(uint8 api, Dem_EventIdType id, boolean early)
{
    if (!Dem_Ready(api, early)) {
        return AOSAR_DEM_EVENT_COUNT;
    }
    const uint32 index = Dem_FindEvent(id);
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    if ((index < (AOSAR_DEM_EVENT_COUNT)) && !Dem_Available(index)) {
        return AOSAR_DEM_EVENT_COUNT;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    if ((index == (AOSAR_DEM_EVENT_COUNT)) && !Dem_UnavailableEvent(id)) {
        Dem_Error(api, DEM_E_PARAM_DATA);
    }
    return index;
}

#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
static boolean Dem_Lit(uint32 index)
{
    return Dem_Lamps[index].Failures ==
           Aosar_DemIndicatorBindings[index].FailureThreshold;
}

static void Dem_ResetLamps(uint32 event)
{
    for (uint32 i = Dem_FirstLamp(event); Dem_LampOf(i, event); ++i) {
        Dem_Lamps[i] = (Dem_LampType){ 0u };
    }
}

/* A failure counts once per operation cycle. A new occurrence following
 * immediate healing starts at one, even in that same cycle. */
static void Dem_UpdateLamps(uint32 event, boolean first, boolean passed)
{
    const boolean immediate = Dem_HealOnPass(event);
    const Dem_UpdateType *update = &Dem_Pending[event];
    for (uint32 i = Dem_FirstLamp(event); Dem_LampOf(i, event); ++i) {
        Dem_LampType *lamp = &Dem_Lamps[i];
        if (update->Failed) {
            const boolean lit = Dem_Lit(i);
            lamp->Healing = 0u;
            if (!lit && (first || (lamp->Failures == 0u))) {
                ++lamp->Failures;
            }
            /* A pass can release a previously lit lamp or one that
             * reached its threshold earlier in the same batch. */
            if (immediate && update->Healed &&
                (lit || (update->Repeated && Dem_Lit(i)))) {
                lamp->Failures = 1u;
            }
        }
        if (immediate && passed && Dem_Lit(i)) {
            *lamp = (Dem_LampType){ 0u };
        }
    }
}

/* Only a completed, tested and failure-free operation cycle heals. */
static void Dem_HealLamps(uint32 event)
{
    for (uint32 i = Dem_FirstLamp(event); Dem_LampOf(i, event); ++i) {
        Dem_LampType *lamp = &Dem_Lamps[i];
        const uint8 limit = Aosar_DemIndicatorBindings[i].HealingThreshold;
        if (Dem_Lit(i) && (((uint32)lamp->Healing + 1u) < limit)) {
            ++lamp->Healing;
        } else {
            *lamp = (Dem_LampType){ 0u };
        }
    }
}
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

/* History holds only the external request. Automatic WIR follows the
 * live counters, including immediately after restoring them. */
static uint8 Dem_EventBits(uint32 event)
{
    uint8 bits = Dem_History[event].Bits;
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = Dem_FirstLamp(event); Dem_LampOf(i, event); ++i) {
        if (Dem_Lit(i)) {
            bits |= DEM_UDS_STATUS_WIR;
        }
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    return bits;
}

#ifdef AOSAR_DEM_INDICATOR_COUNT
Std_ReturnType Dem_GetIndicatorStatus(uint8 IndicatorId,
                                      Dem_IndicatorStatusType *IndicatorStatus)
{
    if (!Dem_Ready(0x29u, FALSE)) {
        return E_NOT_OK;
    }
    if (IndicatorStatus == NULL_PTR) {
        Dem_Error(0x29u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    uint32 key = 0u;
    while ((key < (AOSAR_DEM_INDICATOR_COUNT)) &&
           (Aosar_DemIndicatorIds[key] != IndicatorId)) {
        ++key;
    }
    if (key == (AOSAR_DEM_INDICATOR_COUNT)) {
        Dem_Error(0x29u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    /* Generated priorities and SWS_Dem_00930 service values differ. */
    static const Dem_IndicatorStatusType modes[] = {
        DEM_INDICATOR_OFF,        DEM_INDICATOR_CONTINUOUS,
        DEM_INDICATOR_SLOW_FLASH, DEM_INDICATOR_FAST_FLASH,
        DEM_INDICATOR_BLINKING,   DEM_INDICATOR_BLINK_CONT
    };
    Aosar_DemIndicatorModeType mode = AOSAR_DEM_INDICATOR_OFF;
    for (uint32 i = 0u; i < (AOSAR_DEM_INDICATOR_LINK_COUNT); ++i) {
        const Aosar_DemIndicatorBindingType *row =
            &Aosar_DemIndicatorBindings[i];
        if ((row->IndicatorIndex == key) && (row->Behaviour > mode) &&
            Dem_Lit(i)) {
            mode = row->Behaviour;
        }
    }
    *IndicatorStatus = modes[mode];
#else
    *IndicatorStatus = DEM_INDICATOR_OFF;
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    return E_OK;
}
#endif /* defined(AOSAR_DEM_INDICATOR_COUNT) */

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
    *UDSStatusByte = Dem_EventBits(i);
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

#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
boolean Dem_StorageMet(uint32 index)
{
    const uint32 required = Aosar_DemStorageMasks[index];
    return (Dem_StorageConditions & required) == required;
}

Std_ReturnType Dem_SetStorageCondition(uint8 StorageConditionID,
                                       boolean ConditionFulfilled)
{
    if (!Dem_Ready(0x38u, FALSE)) {
        return E_NOT_OK;
    }
    if (StorageConditionID >= (AOSAR_DEM_STORAGE_CONDITION_COUNT)) {
        Dem_Error(0x38u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    const uint32 bit = (uint32)1u << StorageConditionID;
    if (ConditionFulfilled) {
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
        /* SWS_Dem_01113. Only the last missing bit fulfills the group. */
        if ((Dem_StorageConditions & bit) == 0u) {
            for (uint32 i = 0u; i < (AOSAR_DEM_INIT_MONITOR_COUNT); ++i) {
                const uint32 event = Aosar_DemInitMonitorIndices[i];
                if (Dem_History[event].Reported &&
                    ((Aosar_DemStorageMasks[event] &
                      ~Dem_StorageConditions) == bit)) {
                    Dem_History[event].Reported = FALSE;
                    Dem_RequestMonitorInit(event,
                                           DEM_INIT_MONITOR_STORAGE_REENABLED);
                }
            }
        }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
        Dem_StorageConditions |= bit;
    } else {
        Dem_StorageConditions &= ~bit;
    }
    return E_OK;
}
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */

/* SWS_Dem_01309. The monitor may fail before storage becomes possible. */
static boolean Dem_FailureForStorage(const Dem_UpdateType *update)
{
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    return update->StoreFailed;
#else
    return update->Failed;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
}

/* Count a failure in this cycle only if it is still pending. */
static uint32 Dem_PriorTrips(const Dem_HistoryType *state)
{
    const uint8 failure = DEM_UDS_STATUS_TFTOC | DEM_UDS_STATUS_PDTC;
    boolean counted = (state->Bits & failure) == failure;
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    counted = counted && state->CountFailure;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if (state->Retired) {
        counted = FALSE;
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    return (uint32)state->Previous + (counted ? 1u : 0u);
}

/* Use the same confirmation rule at each TF edge and at commit. */
static boolean Dem_ConfirmsAt(uint32 i, boolean failed, uint8 failureLimit)
{
    const Dem_HistoryType *state = &Dem_History[i];
    const Dem_UpdateType *update = &Dem_Pending[i];
    const uint32 previous = Dem_PriorTrips(state);
    const uint32 count = failed ? ((uint32)state->Previous + 1u) : previous;
    return (update->Original && (count >= state->Threshold)) ||
           ((update->Limit != 0u) && (previous >= update->Limit)) ||
           ((failureLimit != 0u) && (count >= failureLimit));
}

static boolean Dem_Confirms(uint32 i, boolean failed)
{
    return Dem_ConfirmsAt(i, failed, Dem_Pending[i].FailureLimit);
}

#ifdef AOSAR_NATIVE_DEM_DTC
#if defined(DEM_COUNT_RISES) || defined(AOSAR_DEM_CYCLE_COUNTERS)
static uint8 Dem_Increment(uint8 value)
{
    return (value < 255u) ? (uint8)((uint32)value + 1u) : value;
}
#endif /* Edge and cycle counters */
#ifdef AOSAR_DEM_OCCURRENCE
/* SWS_Dem_00524, SWS_Dem_00580. A later confirmation must not
 * retroactively qualify earlier edges in the same batch. */
uint8 Dem_OccurrenceRises(uint32 dtc)
{
    const Dem_TripType *trip = &Dem_Trips[dtc];
    if ((Aosar_DemMemories[Dem_MemoryOf(dtc)].Occurrence ==
         AOSAR_DEM_PROCESS_OCCCTR_TF) ||
        ((trip->Before & DEM_UDS_STATUS_CDTC) != 0u)) {
        return trip->Rises;
    }
    return (trip->ConfirmedRises < trip->Rises) ? trip->ConfirmedRises
                                                : trip->Rises;
}
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
/* The first request wins if restored members kept TF high throughout.
 * Otherwise the last rise wins. Keep the first position when replacing
 * a provisional rise, even if other codes arrived between the two. */
static void Dem_QueueEarly(uint32 dtc, boolean queued)
{
    if (queued) {
        boolean seen = FALSE;
        uint32 kept = 0u;
        for (uint32 i = 0u; i < Dem_EarlyCount; ++i) {
            const uint16 code = Dem_EarlyOrder[i];
            if ((code != dtc) || !seen) {
                Dem_EarlyOrder[kept] = code;
                ++kept;
            }
            if (code == dtc) {
                seen = TRUE;
            }
        }
        Dem_EarlyCount = kept;
    }
    Dem_EarlyOrder[Dem_EarlyCount] = (uint16)dtc;
    ++Dem_EarlyCount;
}
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#ifdef DEM_RECONCILE_RISE
/* At a provisional rise no reported member is still failed. A later
 * pass or lower limit cannot qualify an earlier edge. */
static void Dem_MarkEarlyRise(uint32 dtc)
{
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
    uint32 row = 0u;
#else
    if ((Dem_Trips[dtc].Flags & DEM_TRIP_PASS) == 0u) {
        return;
    }
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == dtc) {
            Dem_UpdateType *member = &Dem_Pending[link->EventIndex];
            member->PassedBeforeRise = member->Passed;
#ifdef DEM_COUNT_RISES
            if (member->Passed) {
                member->AfterPass = Dem_Increment(member->AfterPass);
            }
#endif /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_OCCURRENCE
            if (member->Failed) {
                member->SinceFailure = Dem_Increment(member->SinceFailure);
            }
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        }
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
        if (Dem_NeedsLimits(link)) {
            if (link->DtcIndex == dtc) {
                const Dem_UpdateType *member = &Dem_Pending[link->EventIndex];
                Dem_LimitsType *limits = &Dem_EarlyLimits[row];
                limits->Values[limits->Next] = (member->SinceFailure != 0u)
                                                   ? member->FailureLimit
                                                   : member->Limit;
                ++limits->Next;
                if (limits->Next == DEM_LIMIT_EDGES) {
                    limits->Next = 0u;
                }
            }
            ++row;
        }
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
    }
}
#endif /* defined(DEM_RECONCILE_RISE) */

/* Append a mapped DTC, detaching its earlier request on requalification.
 * DTC indices are at most 65534. Zero denotes an absent link. */
static void Dem_QueueTrip(uint32 dtc, boolean queued)
{
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    if (Dem_AwaitingHistory) {
        Dem_QueueEarly(dtc, queued);
        return;
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    const uint16 key = (uint16)(dtc + 1u);
    Dem_TripType *trip = &Dem_Trips[dtc];
    if (Dem_LastTrip == key) {
        return;
    }
    if (queued) {
        if (trip->Prev == 0u) {
            Dem_FirstTrip = trip->Next;
        } else {
            Dem_Trips[trip->Prev - 1u].Next = trip->Next;
        }
        Dem_Trips[trip->Next - 1u].Prev = trip->Prev;
    }
    if (Dem_LastTrip == 0u) {
        Dem_FirstTrip = key;
    } else {
        Dem_Trips[Dem_LastTrip - 1u].Next = key;
    }
    trip->Prev = Dem_LastTrip;
    trip->Next = 0u;
    Dem_LastTrip = key;
}

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
static uint32 Dem_PrestoreIndex(uint16 id)
{
    uint32 i = 0u;
    while ((i < (AOSAR_DEM_PRESTORE_EVENT_COUNT)) &&
           (Aosar_DemPrestoreEvents[i] < id)) {
        ++i;
    }
    if ((i < (AOSAR_DEM_PRESTORE_EVENT_COUNT)) &&
        (Aosar_DemPrestoreEvents[i] == id)) {
        return i;
    }
    return AOSAR_DEM_PRESTORE_EVENT_COUNT;
}

static uint32 Dem_PrestoreSlot(uint32 owner)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        if (Dem_Prestored[i].Owner == owner) {
            return i;
        }
    }
    return AOSAR_DEM_PRESTORE_SLOTS;
}

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
const uint8 *Dem_CandidateData(uint32 event)
{
    const uint32 slot = Dem_PrestoreSlot(event + 1u);
    if ((slot < (AOSAR_DEM_PRESTORE_SLOTS)) && !Dem_Prestored[slot].Expired) {
        return Dem_Prestored[slot].Data;
    }
    return NULL_PTR;
}

void Dem_RestoreCandidate(uint32 event, const uint8 *data, uint32 width)
{
    /* SWS_Dem_00465. A pass before Init can end a restored failure.
     * A later pass must still let an earlier queued failure sample. */
    const Dem_UpdateType *update = &Dem_Pending[event];
    const uint32 dtc = Dem_EventDtc(event);
    const boolean ended = update->EarlyPass && Dem_AllowsPass(event) &&
                          ((Dem_History[event].Bits & DEM_UDS_STATUS_TF) != 0u);
    uint8 allowed = 0xffu;
    if (ended) {
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
        /* A lower threshold can confirm the old trip before the pass. */
        if ((update->PassLimit == 0u) ||
            (Dem_PriorTrips(&Dem_History[event]) < update->PassLimit) ||
            !Dem_FrameRequested(dtc, DEM_UDS_STATUS_CDTC)) {
            return;
        }
        allowed = DEM_UDS_STATUS_CDTC;
#else
        return;
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    } else if (update->EarlyRecovery) {
        /* Dem_RestoreOwners will check the provisional TF rise. */
        allowed = update->Triggers | DEM_UDS_STATUS_TF;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
        if (!Dem_ConfirmsAt(event, TRUE, update->RecoveryLimit)) {
            allowed &= (0xffu ^ DEM_UDS_STATUS_CDTC);
        }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    } else {
        /* No falling edge before Init. */
    }
    const uint32 slot = Dem_PrestoreSlot(0u);
    if (slot < (AOSAR_DEM_PRESTORE_SLOTS)) {
        Dem_PrestoreType *sample = &Dem_Prestored[slot];
        sample->Owner = (uint16)(event + 1u);
        sample->Dtc = (uint16)dtc;
        sample->Expired = ended || update->EarlyRecovery;
        sample->Allowed = allowed;
        for (uint32 i = 0u; i < width; ++i) {
            sample->Data[i] = data[i];
        }
    }
}
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

/* Called before incrementing the provisional count. Multiple rises of
 * one event can straddle the prefix suppressed by restored history. */
static void Dem_BindRise(uint32 event, uint32 dtc)
{
    Dem_UpdateType *sample = &Dem_Pending[event];
#ifdef DEM_COUNT_RISES
    const uint32 edge = Dem_Trips[dtc].Rises;
    if (edge == 255u) {
        return;
    }
#ifdef DEM_RECONCILE_RISE
    if (Dem_AwaitingHistory) {
        const uint32 row =
            Dem_PrestoreIndex(Aosar_DemEventCycles[event].EventId);
        if (row < (AOSAR_DEM_PRESTORE_EVENT_COUNT)) {
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
            if (!sample->Failed) {
                sample->FirstRise = (uint8)(edge + 1u);
            }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
            Dem_EarlyEdges[row][edge / 8u] |= (uint8)(1u << (edge % 8u));
        }
        return;
    }
#endif /* defined(DEM_RECONCILE_RISE) */
    if ((sample->Triggers & DEM_UDS_STATUS_TF) == 0u) {
        sample->Rise = (uint8)(edge + 1u);
    }
#else
    (void)dtc;
#endif /* defined(DEM_COUNT_RISES) */
    sample->Triggers |= DEM_UDS_STATUS_TF;
}

#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
/* Record the member causing each transition. A later failure of a
 * different member can confirm a DTC while the first still owns TF. */
static void Dem_BindSample(uint32 event, uint32 dtc, uint8 report)
{
    Dem_UpdateType *sample = &Dem_Pending[event];
    const Dem_TripType *trip = &Dem_Trips[dtc];
    if ((report == DEM_TRIP_FDC) && ((trip->Flags & DEM_TRIP_FDC) == 0u)) {
        sample->Triggers |= DEM_FRAME_THRESHOLD;
    }
#ifdef DEM_RECONCILE_RISE
    if (Dem_AwaitingHistory &&
        ((report == DEM_TRIP_FAIL) || (report == DEM_TRIP_LIMIT)) &&
        ((sample->Triggers & DEM_UDS_STATUS_CDTC) == 0u)) {
        /* Provisional only. Each mapped member occupies at most one row. */
        sample->Triggers |= DEM_UDS_STATUS_CDTC;
        Dem_EarlyMembers[Dem_EarlyMemberCount] = (uint16)event;
        ++Dem_EarlyMemberCount;
    }
#endif /* defined(DEM_RECONCILE_RISE) */
    if (report == DEM_TRIP_FAIL) {
        if ((trip->Flags & DEM_TRIP_FAIL) == 0u) {
            sample->Triggers |= DEM_UDS_STATUS_TFTOC | DEM_UDS_STATUS_PDTC;
        }
        if ((trip->Failures != 0u) &&
            ((sample->Triggers & DEM_FRAME_EVERY) == 0u)) {
            sample->Triggers |= DEM_FRAME_EVERY;
            sample->Failure = trip->Failures;
        }
    }
}
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

#ifdef DEM_MONITOR_READERS
/* SWS_Dem_01330. Latch only on the first crossing or failure. A later
 * report changes the live words, not the argument of a deferred read. */
static void Dem_BindWord(uint32 event, uint32 dtc, uint8 report)
{
    const uint32 slot = Dem_WordSlot(dtc);
    if (slot < (AOSAR_DEM_MONITOR_DATA_COUNT)) {
        Dem_MonitorDataType word = Dem_Words[slot][0];
#if (AOSAR_DEM_TIME_CLASS_COUNT) > 0u
        if (Aosar_DemEvents[event].Algorithm == AOSAR_DEM_TIME_BASED) {
            word = Dem_TimerWord[event];
        }
#endif /* Timer classes */
        if (report == DEM_TRIP_FDC) {
            Dem_FdcWord[slot] = word;
        } else {
            Dem_PendingWord[slot] = word;
        }
    }
}
#endif /* defined(DEM_MONITOR_READERS) */

/* SWS_Dem_00163, SWS_Dem_00787. Sample each member before changing
 * its pending result. Only a zero-to-one transition of the combined
 * TF refreshes chronology. At most 65535 distinct members can fail. */
static void Dem_TripReport(uint32 event, uint8 report)
{
    const uint32 dtc = Dem_EventDtc(event);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return;
    }
    if (report == DEM_TRIP_FDC) {
        /* The memory, frame and extended record can be armed independently. */
        boolean armed = Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger ==
                        AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD;
#ifdef DEM_FRAME_FDC
        armed = armed || (!Dem_FdcCaptured[dtc] &&
                          Dem_FrameRequested(dtc, DEM_FRAME_THRESHOLD));
#endif /* defined(DEM_FRAME_FDC) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
        armed = armed || (!Dem_ExternalFdc[dtc] &&
                          Dem_ExternalRequested(dtc, DEM_EXT_THRESHOLD));
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
        if (!armed) {
            return;
        }
    }
    boolean rise = FALSE;
    const boolean falling = (report == DEM_TRIP_PASS) ||
                            (report == DEM_TRIP_RESET);
    if ((report == DEM_TRIP_FAIL) || falling) {
        const boolean active =
            (Dem_ReportedMonitor(event) & DEM_MONITOR_STATUS_TF) != 0u;
        if ((report == DEM_TRIP_FAIL) && !active) {
            rise = Dem_FailedMembers[dtc] == 0u;
            ++Dem_FailedMembers[dtc];
        } else if (falling && active) {
            --Dem_FailedMembers[dtc];
        } else {
            /* The member retained its result. */
        }
    }
    Dem_TripType *trip = &Dem_Trips[dtc];
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    /* SWS_Dem_00455. Keep combined TF accurate, but do not queue an
     * admission, sample or FDC crossing for a blocked report. */
    if (!Dem_StorageMet(event)) {
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
        /* TFTOC can rise only once. A later eligible report in this
         * batch can set pending but cannot inherit that earlier edge. */
        if ((report == DEM_TRIP_FAIL) &&
            ((trip->Flags & DEM_TRIP_FAIL) == 0u)) {
            trip->BlockedCycleEdge = TRUE;
        }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
        return;
    }
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef DEM_MONITOR_READERS
    if (((report == DEM_TRIP_FDC) || (report == DEM_TRIP_FAIL)) &&
        ((trip->Flags & report) == 0u)) {
        Dem_BindWord(event, dtc, report);
    }
#endif /* defined(DEM_MONITOR_READERS) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    /* SWS_Dem_01308. A report is independent of a combined TF edge. */
    if ((report == DEM_TRIP_FAIL) && (trip->Failures < 65535u) &&
        Dem_FrameRequested(dtc, DEM_FRAME_EVERY)) {
        ++trip->Failures;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if ((report == DEM_TRIP_PASS) && ((trip->Flags & DEM_TRIP_FDC) != 0u)) {
        trip->Flags |= DEM_TRIP_AFTER_FDC;
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    uint8 requests = DEM_TRIP_FAIL | DEM_TRIP_LIMIT | DEM_TRIP_FDC;
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    /* SWS_Dem_01070. A pass cannot reserve an admission position for
     * a later threshold crossing. Residency is stable until processing. */
    /* SWS_Dem_01070 uses the combined TF fall, even without a pass. */
    const uint8 falls = DEM_TRIP_PASS | DEM_TRIP_RESET;
    if ((falling || ((trip->Flags & falls) != 0u)) &&
        Dem_Stored(dtc) && Dem_ExternalRequested(dtc, DEM_EXT_PASSED)) {
        requests |= falls;
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    const boolean queued = (trip->Flags & requests) != 0u;
    if (rise || (!queued && ((report & requests) != 0u))) {
        Dem_QueueTrip(dtc, queued);
    }
#if defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
    defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
    Dem_BindSample(event, dtc, report);
#endif /* Configured prestorage */
#if defined(AOSAR_DEM_OCCURRENCE) || \
    (defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
     defined(AOSAR_DEM_FREEZE_RECORD_COUNT))
    if ((report == DEM_TRIP_FAIL) || (report == DEM_TRIP_LIMIT)) {
        const boolean failed =
            (report == DEM_TRIP_FAIL) ||
            Dem_FailureForStorage(&Dem_Pending[event]);
        if (Dem_Confirms(event, failed)) {
#if defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
    defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
            if (!trip->Confirming) {
                Dem_Pending[event].Triggers |= DEM_UDS_STATUS_CDTC;
            }
#endif /* Configured prestorage */
            trip->Confirming = TRUE;
        }
    }
#endif /* Confirmation tracking */
    if (rise) {
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
        Dem_BindRise(event, dtc);
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#ifdef DEM_COUNT_RISES
        trip->Rises = Dem_Increment(trip->Rises);
#endif /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_OCCURRENCE
        if (trip->Confirming) {
            trip->ConfirmedRises = Dem_Increment(trip->ConfirmedRises);
        }
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
        if (Dem_AwaitingHistory && !Dem_Pending[event].Failed) {
            Dem_Pending[event].SinceFailure = 1u;
        }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#ifdef DEM_RECONCILE_RISE
        if (Dem_AwaitingHistory) {
            Dem_MarkEarlyRise(dtc);
        }
#endif /* defined(DEM_RECONCILE_RISE) */
        trip->Flags |= DEM_TRIP_RISE;
    }
    trip->Flags |= report;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

Std_ReturnType Dem_ResetEventStatus(Dem_EventIdType EventId)
{
    const uint32 index = Dem_Event(0x05u, EventId, FALSE);
    if (index == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    Dem_UpdateType *update = &Dem_Pending[index];
    const uint8 bits = Dem_History[index].Bits;
    /* SWS_Dem_00638. An earlier qualified report in this batch will
     * clear TNCTOC before this request could take effect. */
    if (((bits & DEM_UDS_STATUS_TNCTOC) == 0u) || update->Failed ||
        update->Passed) {
        return E_NOT_OK;
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    if (!update->Reset && ((bits & DEM_UDS_STATUS_TF) != 0u)) {
        Dem_TripReport(index, DEM_TRIP_RESET);
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    update->Reset = TRUE;
    update->ResetProgress = TRUE;
    return E_OK;
}

void Dem_ApplyResetProgress(uint32 index)
{
    if (Dem_Pending[index].ResetProgress) {
        Dem_ClearProgress(index);
        Dem_Pending[index].ResetProgress = FALSE;
    }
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
#ifdef AOSAR_NATIVE_DEM_DTC
    /* A lower threshold could confirm or store a code without a report. */
    if (Dem_SettingBlocked(i)) {
        return E_NOT_OK;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    if (!Aosar_DemEventCycles[i].Adaptable) {
        return E_NOT_OK;
    }
    Dem_UpdateType *update = &Dem_Pending[i];
    update->Threshold = FailureCycleCounterThreshold;
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    if (!Dem_StorageMet(i)) {
        /* Keep the new threshold without confirming a blocked trip. */
        return E_OK;
    }
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    if (Dem_FailureForStorage(update)) {
        update->FailureLimit =
            Dem_LowerLimit(update->FailureLimit, FailureCycleCounterThreshold);
    } else {
        /* A later change applies to the new failure count only. */
        update->Limit =
            Dem_LowerLimit(update->Limit, FailureCycleCounterThreshold);
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_TripReport(i, DEM_TRIP_LIMIT);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    return E_OK;
}

Std_ReturnType Dem_SetWIRStatus(Dem_EventIdType EventId, boolean WIRStatus)
{
    const uint32 i = Dem_Event(0x7au, EventId, FALSE);
    if (i == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    if (Dem_SettingBlocked(i)) {
        return E_NOT_OK;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    Dem_Pending[i].Indicator = WIRStatus ? 2u : 1u;
    return E_OK;
}

boolean Dem_Record(uint32 index, boolean failed)
{
    Dem_UpdateType *update = &Dem_Pending[index];
    const Dem_HistoryType *state = &Dem_History[index];
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    const boolean permitted = Dem_StorageMet(index);
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    if (!permitted) {
        Dem_History[index].Reported = TRUE;
    }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    if (failed) {
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
        const boolean first = permitted && !update->StoreFailed;
        update->StoreFailed = update->StoreFailed || permitted;
#else
        const boolean first = !update->Failed;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
        if (first) {
            update->Original = update->Threshold == 0u;
            update->FailureLimit = update->Threshold;
        }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
        if (update->Passed) {
            update->Healed = TRUE;
            update->Repeated = update->Failed;
        }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
        Dem_TripReport(index, DEM_TRIP_FAIL);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
        update->Failed = TRUE;
        update->Passed = FALSE;
    } else if (Aosar_DemEventCycles[index].Recoverable ||
               (!update->Failed &&
                ((state->Bits & DEM_UDS_STATUS_TFTOC) == 0u))) {
#ifdef AOSAR_NATIVE_DEM_DTC
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
        if (Dem_AwaitingHistory) {
            if (update->Failed && !update->EarlyRecovery) {
                update->EarlyRecovery = TRUE;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
                update->RecoveryLimit = update->FailureLimit;
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            } else if (!update->Failed && !update->EarlyPass) {
                update->EarlyPass = TRUE;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
                update->PassLimit = update->Limit;
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            } else {
                /* Further passes do not end another trip. */
            }
        }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
        /* SWS_Dem_00465. A pass without a falling TF is insufficient.
         * Keep a candidate for a failure already queued in this batch. */
        if ((Dem_ReportedMonitor(index) & DEM_MONITOR_STATUS_TF) != 0u) {
            const uint32 slot = Dem_PrestoreSlot(index + 1u);
            if (slot < (AOSAR_DEM_PRESTORE_SLOTS)) {
                if (update->Triggers == 0u) {
                    Dem_Prestored[slot].Owner = 0u;
                } else {
                    Dem_Prestored[slot].Allowed &= update->Triggers;
                    Dem_Prestored[slot].Expired = TRUE;
                }
            }
        }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
        Dem_TripReport(index, DEM_TRIP_PASS);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
        update->Passed = TRUE;
    }
    return !update->Passed;
}

#ifdef AOSAR_NATIVE_DEM_DTC
void Dem_FdcReached(uint32 index)
{
    Dem_TripReport(index, DEM_TRIP_FDC);
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef DEM_STATUS_NOTIFY
static void Dem_PublishChange(uint32 index, uint8 before);
#endif /* defined(DEM_STATUS_NOTIFY) */

static void Dem_Apply(uint32 i)
{
    Dem_HistoryType *state = &Dem_History[i];
    const Dem_UpdateType *update = &Dem_Pending[i];
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    /* Displacement clears pending but cannot start a new lamp cycle. */
    const boolean firstFailure = (state->Bits & DEM_UDS_STATUS_TFTOC) == 0u;
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    const boolean store = Dem_FailureForStorage(update);
    const boolean confirms = Dem_Confirms(i, store);
#ifdef DEM_STATUS_NOTIFY
    /* Avoid scanning indicator bindings twice for idle events. */
    if (!update->Failed && !update->Passed && !update->Reset && !confirms &&
        (update->Threshold == 0u) && (update->Indicator == 0u)) {
        return;
    }
    const uint8 before = Dem_EventBits(i);
#endif /* defined(DEM_STATUS_NOTIFY) */
    if (update->Reset) {
        /* SWS_Dem_00187. Leave test completion, monitor and prestore
         * untouched. A later report in this batch can set TF again. */
        Dem_ApplyResetProgress(i);
        state->Bits &= (0xffu ^ DEM_UDS_STATUS_TF);
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if (update->Failed) {
        state->Retired = FALSE;
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    if (update->Threshold != 0u) {
        state->Threshold = update->Threshold;
    }
    if (update->Failed || update->Passed) {
        state->Bits &=
            (0xffu ^ (DEM_UDS_STATUS_TNCSLC | DEM_UDS_STATUS_TNCTOC));
        if (update->Failed) {
            state->Bits |= DEM_UDS_STATUS_TF | DEM_UDS_STATUS_TFTOC |
                           DEM_UDS_STATUS_TFSLC;
            if (store) {
                state->Bits |= DEM_UDS_STATUS_PDTC;
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
                state->CountFailure = TRUE;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
            }
        }
        if (update->Passed && Dem_AllowsPass(i)) {
            state->Bits &= (0xffu ^ DEM_UDS_STATUS_TF);
        }
    }
    if (confirms) {
        state->Bits |= DEM_UDS_STATUS_CDTC;
        state->Previous = 0u;
    }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    if (update->Failed || update->Passed) {
        Dem_UpdateLamps(i, firstFailure,
                        update->Passed &&
                            ((state->Bits & DEM_UDS_STATUS_TF) == 0u));
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    if (update->Indicator == 2u) {
        state->Bits |= DEM_UDS_STATUS_WIR;
    } else if (update->Indicator == 1u) {
        state->Bits &= (0xffu ^ DEM_UDS_STATUS_WIR);
    } else {
        /* Preserve the last external request. */
    }
#ifdef DEM_STATUS_NOTIFY
    Dem_PublishChange(i, before);
#endif /* defined(DEM_STATUS_NOTIFY) */
}

#ifdef AOSAR_NATIVE_DEM_DTC
static uint8 Dem_Readiness(uint8 combined)
{
    uint8 result = combined;
    /* Table 7.3. Evaluate both readiness exclusions on the unmasked OR. */
    if ((combined & DEM_UDS_STATUS_TFSLC) != 0u) {
        result &= (0xffu ^ DEM_UDS_STATUS_TNCSLC);
    }
    if ((combined & DEM_UDS_STATUS_TFTOC) != 0u) {
        result &= (0xffu ^ DEM_UDS_STATUS_TNCTOC);
    }
    return result;
}

/* Admission and cycle end fold the unmasked member status before
 * reading a combined code, without rescanning the event table. */
uint8 Dem_EntryStatus(uint32 dtc)
{
    return Dem_Readiness(Dem_Trips[dtc].After);
}

/* A skipped event lets both sides of a change use the same siblings.
 * The event count is outside the index domain and includes every row. */
static boolean Dem_MemberUnion(uint32 dtc, uint32 skip, uint8 *result)
{
    uint8 combined = 0u;
    boolean found = FALSE;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if ((link->DtcIndex == dtc) && (link->EventIndex != skip)) {
            combined |= Dem_EventBits(link->EventIndex);
            found = TRUE;
        }
    }
    *result = combined;
    return found;
}

static boolean Dem_Combined(uint32 dtc, uint8 *result)
{
    uint8 combined;
    const boolean found =
        Dem_MemberUnion(dtc, AOSAR_DEM_EVENT_COUNT, &combined);
    *result = Dem_Readiness(combined);
    return found;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef DEM_STATUS_NOTIFY
static void Dem_PublishChange(uint32 index, uint8 before)
{
    const uint8 after = Dem_EventBits(index);
    if (before == after) {
        return;
    }
#ifdef DEM_UDS_NOTIFY
    Dem_NotifyUds(index, before, after);
#endif /* defined(DEM_UDS_NOTIFY) */
#ifdef AOSAR_DEM_DTC_CHANGE_COUNT
    /* SWS_Dem_00284 and 01050. Observe each member commit, even if
     * another member of this DTC will change later in the same batch. */
    const uint32 dtc = Dem_EventDtc(index);
    if ((dtc < (AOSAR_DEM_DTC_COUNT)) && (Dem_MemoryOf(dtc) == 0u)) {
        uint8 siblings = 0u;
#if (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON
        (void)Dem_MemberUnion(dtc, index, &siblings);
#endif /* (AOSAR_DEM_COMBINE_ON_STORAGE) == STD_ON */
        const uint8 oldStatus = Dem_Readiness(before | siblings);
        const uint8 newStatus = Dem_Readiness(after | siblings);
        if (oldStatus != newStatus) {
            Dem_NotifyDtc(Aosar_DemDtcs[dtc].Value, oldStatus, newStatus);
        }
    }
#endif /* defined(AOSAR_DEM_DTC_CHANGE_COUNT) */
}
#endif /* defined(DEM_STATUS_NOTIFY) */

#ifdef AOSAR_NATIVE_DEM_DTC
#ifdef AOSAR_NATIVE_DEM_NVM
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
/* Legacy DMC images have no eviction log or insertion order. Validation
 * guarantees space for all mapped codes. Prefer an explicit owner flag
 * or aging phase over UDS evidence, which can survive aging. */
static boolean Dem_HasRecord(uint32 dtc, uint8 bits)
{
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const uint32 age = Dem_AgingIndex(dtc);
    if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
        return (Dem_Aging[age].Phase == DEM_AGE_WAITING) ||
               (Dem_Aging[age].Phase == DEM_AGE_PASSED);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    const uint32 first = Dem_FirstIndex(dtc);
    if (first < (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) {
        return Dem_Occurred[first];
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
    const boolean confirmed = Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger ==
                              AOSAR_DEM_TRIGGER_ON_CONFIRMED;
    return (bits & (confirmed ? DEM_UDS_STATUS_CDTC : DEM_UDS_STATUS_TFSLC)) !=
           0u;
}
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
/* Walk back to the first edge qualified by the restored history.
 * A threshold reached before the failure stays effective even if
 * raised again. The first failure can also use the restored limit. */
static uint8 Dem_QualifiedRises(uint32 event, const Dem_LimitsType *limits,
                                uint8 rises)
{
    const Dem_UpdateType *update = &Dem_Pending[event];
    const Dem_HistoryType *state = &Dem_History[event];
    const uint32 prior = Dem_PriorTrips(state);
    const uint32 failed = (uint32)state->Previous + 1u;
    const boolean atFailure =
        ((update->Limit != 0u) && (prior >= update->Limit)) ||
        (update->Original && (failed >= state->Threshold));
    uint32 pos = limits->Next;
    uint8 count = 0u;
    while ((count < rises) && (count < DEM_LIMIT_EDGES)) {
        pos = ((pos == 0u) ? DEM_LIMIT_EDGES : pos) - 1u;
        const uint8 limit = limits->Values[pos];
        const boolean after = count < update->SinceFailure;
        if (!(after && atFailure) &&
            ((limit == 0u) || (limit > (after ? failed : prior)))) {
            break;
        }
        ++count;
    }
    return count;
}
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
/* Rebind only surviving TF edges. An invalid provisional edge must not
 * consume a sample supplied between Init and the first task. */
static void Dem_RestoreOwners(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_EVENT_COUNT); ++i) {
        const uint32 event = Dem_FindEvent(Aosar_DemPrestoreEvents[i]);
        const Dem_TripType *trip = &Dem_Trips[Dem_EventDtc(event)];
        const uint32 skip = (uint32)trip->Provisional - trip->Rises;
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
        /* A repeated failure can own EVERY without a combined TF rise.
         * Do not transfer its expired sample to a later surviving rise. */
        if (Dem_Pending[event].EarlyRecovery &&
            (Dem_Pending[event].FirstRise <= skip)) {
            const uint32 slot = Dem_PrestoreSlot(event + 1u);
            if (slot < (AOSAR_DEM_PRESTORE_SLOTS)) {
                Dem_Prestored[slot].Allowed &= (0xffu ^ DEM_UDS_STATUS_TF);
            }
        }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
        for (uint32 j = skip; j < trip->Provisional; ++j) {
            if ((Dem_EarlyEdges[i][j / 8u] & (1u << (j % 8u))) != 0u) {
                Dem_Pending[event].Triggers |= DEM_UDS_STATUS_TF;
                Dem_Pending[event].Rise = (uint8)(j - skip + 1u);
                break;
            }
        }
    }
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

void Dem_RestoreEntries(void)
{
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
    uint32 row = 0u;
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
    /* Reconcile early reports with the recovered UDS state once. */
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        Dem_FailedMembers[i] = 0u;
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
        Dem_Trips[i].Provisional = Dem_Trips[i].Rises;
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#if defined(AOSAR_DEM_OCCURRENCE) || \
    (defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
     defined(AOSAR_DEM_FREEZE_RECORD_COUNT))
        Dem_Trips[i].Confirming = FALSE;
#endif /* Confirmation tracking */
#if defined(AOSAR_DEM_OCCURRENCE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
        Dem_Trips[i].ConfirmedRises = 0u;
#endif /* Ordered occurrence counters */
    }
#if defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) && \
    defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
    /* Confirmation depends on restored history, not the TF adjustment. */
    for (uint32 i = 0u; i < Dem_EarlyMemberCount; ++i) {
        const uint32 event = Dem_EarlyMembers[i];
        Dem_UpdateType *update = &Dem_Pending[event];
        Dem_TripType *trip = &Dem_Trips[Dem_EventDtc(event)];
        if (!trip->Confirming && Dem_Confirms(event, update->Failed)) {
            trip->Confirming = TRUE;
        } else {
            update->Triggers &= (0xffu ^ DEM_UDS_STATUS_CDTC);
        }
    }
#endif /* Configured prestorage */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        Dem_Trips[link->DtcIndex].After |= Dem_History[link->EventIndex].Bits;
        const Dem_MonitorStatusType status =
            Dem_ReportedMonitor(link->EventIndex);
        if ((status & DEM_MONITOR_STATUS_TF) != 0u) {
            ++Dem_FailedMembers[link->DtcIndex];
        }
#ifdef DEM_RECONCILE_RISE
        /* SWS_Dem_00787, SWS_Dem_01326, SWS_Dem_00800. Any continuously failed
         * member invalidates every provisional rise of this code. */
        const uint32 event = link->EventIndex;
        Dem_TripType *trip = &Dem_Trips[link->DtcIndex];
        const Dem_UpdateType *update = &Dem_Pending[event];
        if ((Dem_History[event].Bits & DEM_UDS_STATUS_TF) != 0u) {
            if (!update->PassedBeforeRise || !Dem_AllowsPass(event)) {
                trip->Flags &= (0xffu ^ DEM_TRIP_RISE);
            }
#ifdef DEM_COUNT_RISES
            const uint8 valid = Dem_AllowsPass(event) ? update->AfterPass : 0u;
            if (valid < trip->Rises) {
                trip->Rises = valid;
            }
#endif /* defined(DEM_COUNT_RISES) */
        }
#ifdef AOSAR_DEM_OCCURRENCE
        uint8 rises = update->SinceFailure;
#ifdef AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT
        if (Dem_NeedsLimits(link)) {
            rises =
                Dem_QualifiedRises(event, &Dem_EarlyLimits[row], trip->Rises);
            ++row;
        }
#endif /* defined(AOSAR_DEM_OCCURRENCE_ADAPTABLE_COUNT) */
        if (Dem_Confirms(event, update->Failed)) {
            trip->Confirming = TRUE;
            if (rises > trip->ConfirmedRises) {
                trip->ConfirmedRises = rises;
            }
        }
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#endif /* defined(DEM_RECONCILE_RISE) */
#ifndef AOSAR_DEM_NVM_ENTRY_COUNT
        if (Dem_HasRecord(link->DtcIndex, Dem_History[link->EventIndex].Bits)) {
            Dem_StoreEntry(link->DtcIndex, 0u, 0x02u);
        }
#endif /* !defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    }
    Dem_RestoreOrder();
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        Dem_Trips[Aosar_DemEventDtcs[i].DtcIndex].After = 0u;
    }
#ifdef DEM_RECONCILE_RISE
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    Dem_RestoreOwners();
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
    Dem_AwaitingHistory = FALSE;
#endif /* defined(DEM_RECONCILE_RISE) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    for (uint32 i = 0u; i < Dem_EarlyCount; ++i) {
        const uint32 dtc = Dem_EarlyOrder[i];
        const Dem_TripType *trip = &Dem_Trips[dtc];
        const boolean queued =
            (trip->Prev != 0u) || (Dem_FirstTrip == (dtc + 1u));
        if (!queued || ((trip->Flags & DEM_TRIP_RISE) != 0u)) {
            Dem_QueueTrip(dtc, queued);
        }
    }
    Dem_EarlyCount = 0u;
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    /* PreInit has no residents yet. Restore a pass-only request once
     * the entries are known. Every other request is already queued. */
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        if ((Dem_Trips[i].Flags == DEM_TRIP_PASS) && Dem_Stored(i) &&
            Dem_ExternalRequested(i, DEM_EXT_PASSED)) {
            Dem_QueueTrip(i, FALSE);
        }
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
}
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

/* SWS_Dem_00442 and SWS_Dem_00443. A displaced entry loses pending
 * immediately. Aging may leave it until a clean operation cycle. */
static void Dem_DropHistory(uint32 dtc, uint8 reset)
{
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    /* A victim may still be queued. Its pending capture is discarded. */
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        const uint32 owner = Dem_Prestored[i].Owner;
        if ((owner != 0u) && (Dem_Prestored[i].Dtc == dtc) &&
            (Dem_Pending[owner - 1u].Triggers != 0u)) {
            Dem_Prestored[i].Owner = 0u;
        }
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
    if (Dem_RecordLocked(dtc)) {
        /* Aging still updates UDS and releases the slot. The bytes are
         * indexed by DTC, so they can stay in place until unlock. */
        Dem_Selected.Retired = TRUE;
    } else {
        Dem_DropRecords(dtc);
    }
    uint8 mask = reset;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    mask |= Dem_PolicyBit(AOSAR_DEM_AGING_CLEAR_TFSLC, DEM_UDS_STATUS_TFSLC);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == dtc) {
#ifdef DEM_STATUS_NOTIFY
            const uint8 before = Dem_EventBits(link->EventIndex);
#endif /* defined(DEM_STATUS_NOTIFY) */
            Dem_HistoryType *state = &Dem_History[link->EventIndex];
            state->Bits &= (0xffu ^ mask);
            state->Previous = 0u;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
            state->Retired = (state->Bits & DEM_UDS_STATUS_PDTC) != 0u;
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
            if ((mask & DEM_UDS_STATUS_PDTC) == 0u) {
                Dem_ResetLamps(link->EventIndex);
            }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef DEM_STATUS_NOTIFY
            Dem_PublishChange(link->EventIndex, before);
#endif /* defined(DEM_STATUS_NOTIFY) */
        }
    }
}

void Dem_Displace(uint32 dtc)
{
    /* All member updates have already committed. Discard any later
     * request based on the victim's pre-displacement status. */
    Dem_Trips[dtc].Flags = 0u;
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    Dem_Trips[dtc].Displaced = TRUE;
#endif /* Ordered entries with first storage */
    Dem_DropHistory(dtc, DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_PDTC);
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const uint32 age = Dem_AgingIndex(dtc);
    if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
        Dem_Aging[age] = (Dem_AgingType){ 0u };
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_DEM_DTC_AGING_COUNT
/* SWS_Dem_00489. A lower limit can admit a previously passed event.
 * TF alone cannot distinguish an untested reset from a qualified pass. */
static boolean Dem_ConfirmedPass(uint32 dtc)
{
    const uint8 mask = DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_TNCTOC |
                       DEM_UDS_STATUS_TF;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        const uint32 event = link->EventIndex;
        if ((link->DtcIndex == dtc) && (Dem_Pending[event].Limit != 0u) &&
            ((Dem_History[event].Bits & mask) == DEM_UDS_STATUS_CDTC)) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Resolve one admission per DTC, after applying every member's bits. */
static void Dem_ObserveAging(uint32 index)
{
    const uint32 dtc = Aosar_DemAgingDtcs[index].DtcIndex;
    const uint8 trip = Dem_Trips[dtc].Flags;
    Dem_AgingType *age = &Dem_Aging[index];
    const boolean active =
        (age->Phase == DEM_AGE_WAITING) || (age->Phase == DEM_AGE_PASSED);
    const boolean failed = (trip & DEM_TRIP_FAIL) != 0u;
    if (failed) {
        age->Count = 0u;
        if (age->Phase == DEM_AGE_REMOVED) {
            age->Phase = DEM_AGE_EMPTY;
        }
    }
    if (!Dem_Stored(dtc)) {
        return;
    }
    if (failed || !active) {
        age->Phase = DEM_AGE_WAITING;
        age->Count = 0u;
    }
    if (age->Phase != DEM_AGE_WAITING) {
        return;
    }
    const boolean preliminary =
        !active && !failed && ((trip & DEM_TRIP_FDC) != 0u);
    const uint8 pass = preliminary ? DEM_TRIP_AFTER_FDC : DEM_TRIP_PASS;
    /* An existing waiting entry still needs a pass, even if a client
     * reapplies the threshold of a confirmed code. */
    if (((trip & pass) != 0u) ||
        (!active && !preliminary && ((trip & DEM_TRIP_LIMIT) != 0u) &&
         Dem_ConfirmedPass(dtc))) {
        uint8 bits;
        if (Dem_Combined(dtc, &bits) && ((bits & DEM_UDS_STATUS_TF) == 0u)) {
            age->Phase = DEM_AGE_PASSED;
        }
    }
}

/* SWS_Dem_00442. Retain pending until a clean operation cycle, but
 * never count that retired occurrence towards another confirmation. */
static void Dem_Retire(uint32 dtc)
{
    Dem_FreeEntry(dtc);
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    Dem_Trips[dtc].Displaced = FALSE;
#endif /* Ordered entries with first storage */
    Dem_DropHistory(dtc, DEM_UDS_STATUS_CDTC);
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    const uint32 first = Dem_FirstIndex(dtc);
    if (first < (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) {
        Dem_Occurred[first] = FALSE;
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
}

/* SWS_Dem_00698. Evaluate the whole DTC before healing or restarting
 * any member, even when the aging cycle is a different cycle. */
static void Dem_AdvanceAging(const boolean *restart)
{
    const uint8 blocked =
        DEM_UDS_STATUS_TF | DEM_UDS_STATUS_WIR |
        Dem_PolicyBit(AOSAR_DEM_AGING_TESTED, DEM_UDS_STATUS_TNCTOC) |
        Dem_PolicyBit(AOSAR_DEM_AGING_NOT_FAILED, DEM_UDS_STATUS_TFTOC);
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        const Aosar_DemAgingType *rule = &Aosar_DemAgingDtcs[i];
        Dem_AgingType *age = &Dem_Aging[i];
        if (!restart[rule->CycleIndex] || (age->Phase != DEM_AGE_PASSED)) {
            continue;
        }
        uint8 bits;
        if (Dem_Combined(rule->DtcIndex, &bits) && ((bits & blocked) == 0u)) {
            ++age->Count;
            if (age->Count == rule->Threshold) {
                age->Phase = DEM_AGE_REMOVED;
                Dem_Retire(rule->DtcIndex);
            }
        }
    }
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

#ifdef AOSAR_DEM_CYCLE_COUNTERS
/* SWS_Dem_00773, 00777, 00781, 01360. Admission has drained the trip
 * queue. Fold readiness before resetting any member. Consume each
 * combined code once, even when its members are not adjacent. */
static void Dem_CountCycles(const boolean *restart)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        const uint32 event = link->EventIndex;
        if (restart[Aosar_DemEventCycles[event].CycleIndex]) {
            Dem_TripType *trip = &Dem_Trips[link->DtcIndex];
            trip->Flags = DEM_TRIP_END;
            trip->After |= Dem_History[event].Bits;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const uint32 dtc = Aosar_DemEventDtcs[i].DtcIndex;
        Dem_TripType *trip = &Dem_Trips[dtc];
        if ((trip->Flags & DEM_TRIP_END) != 0u) {
            Dem_CycleCountsType *counts = Dem_CycleCounts(dtc);
            if (counts != NULL_PTR) {
                const uint8 bits = Dem_EntryStatus(dtc);
                counts->SinceLast = Dem_Increment(counts->SinceLast);
                counts->SinceFirst = Dem_Increment(counts->SinceFirst);
                if ((bits & DEM_UDS_STATUS_TFTOC) != 0u) {
                    counts->Failed = Dem_Increment(counts->Failed);
                }
#ifdef AOSAR_DEM_TESTED_CYCLES
                /* SWS_Dem_01402..01407. One failure completes the
                 * combined test. Otherwise all members must finish. */
                if ((bits & DEM_UDS_STATUS_TNCTOC) == 0u) {
                    counts->TestedLast = Dem_Increment(counts->TestedLast);
                    counts->TestedFirst = Dem_Increment(counts->TestedFirst);
                }
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
            }
            trip->After = 0u;
            trip->Flags = 0u;
        }
    }
}
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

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
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    Dem_AdvanceAging(restart);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    Dem_CountCycles(restart);
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        if (restart[i]) {
            Dem_Qualified[i] = FALSE;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        if (restart[Aosar_DemEventCycles[i].CycleIndex]) {
#ifdef DEM_STATUS_NOTIFY
            const uint8 before = Dem_EventBits(i);
#endif /* defined(DEM_STATUS_NOTIFY) */
#ifdef AOSAR_DEM_FDC_MAXIMA
            /* SWS_Dem_00790. Only cycles reached by this restart. */
            Dem_History[i].CycleMax = 0u;
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#if defined(DEM_FRAME_FDC) || defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
            const uint32 dtc = Dem_EventDtc(i);
            if (dtc < (AOSAR_DEM_DTC_COUNT)) {
#ifdef DEM_FRAME_FDC
                Dem_FdcCaptured[dtc] = FALSE;
#endif /* defined(DEM_FRAME_FDC) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
                Dem_ExternalFdc[dtc] = FALSE;
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
            }
#endif /* FDC records */
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
            if (!Dem_Available(i)) {
                continue;
            }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
            Dem_HistoryType *state = &Dem_History[i];
            if ((state->Bits & DEM_UDS_STATUS_TFTOC) != 0u) {
                if (((state->Bits & DEM_UDS_STATUS_CDTC) == 0u) &&
                    ((state->Bits & DEM_UDS_STATUS_PDTC) != 0u)
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
                    && state->CountFailure
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
                    && !state->Retired
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
                ) {
                    /* Below the threshold, so Previous is at most 253. */
                    ++state->Previous;
                }
            } else if ((state->Bits & DEM_UDS_STATUS_TNCTOC) == 0u) {
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
                Dem_HealLamps(i);
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
                state->Retired = FALSE;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
                state->Previous = 0u;
                state->Bits &= (0xffu ^ DEM_UDS_STATUS_PDTC);
            } else {
                /* Untested cycles do not interrupt confirmation progress. */
            }
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
            state->CountFailure = FALSE;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
            state->Bits &= (0xffu ^ DEM_UDS_STATUS_TFTOC);
            state->Bits |= DEM_UDS_STATUS_TNCTOC;
            Dem_ResetMonitor(i, FALSE);
#ifdef DEM_STATUS_NOTIFY
            Dem_PublishChange(i, before);
#endif /* defined(DEM_STATUS_NOTIFY) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
            Dem_RequestMonitorInit(i, DEM_INIT_MONITOR_RESTART);
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
        }
    }
    Dem_Restart = AOSAR_DEM_CYCLE_COUNT;
}

#ifdef AOSAR_NATIVE_DEM_DTC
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
        const uint32 dtc = Dem_EventDtc(index);
        if (dtc < (AOSAR_DEM_DTC_COUNT)) {
            *DTCOfEvent = Aosar_DemDtcs[dtc].Value;
            return E_OK;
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
    Dem_Selected.NextRecord = 0u;
    Dem_Selected.NextFrame = 0u;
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

/* SWS_Dem_01296, SWS_Dem_00670. Apply the same limit even when
 * the client skips the optional query before requesting a clear. */
static Std_ReturnType Dem_ClearSelection(uint8 api)
{
    const Std_ReturnType result = Dem_Selection(api);
#ifdef AOSAR_DEM_ONLY_CLEAR_ALL_DTCS
    if ((result == E_OK) && (Dem_Selected.Dtc != (AOSAR_DEM_DTC_COUNT))) {
        return DEM_WRONG_DTC;
    }
#endif /* defined(AOSAR_DEM_ONLY_CLEAR_ALL_DTCS) */
    return result;
}

static Std_ReturnType Dem_QuerySelection(uint8 api, uint8 client,
                                         boolean forClear)
{
    if (!Dem_Client(api, client)) {
        return E_NOT_OK;
    }
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        return DEM_BUSY;
    }
    return forClear ? Dem_ClearSelection(api) : Dem_Selection(api);
}

Std_ReturnType Dem_GetDTCSelectionResult(uint8 ClientId)
{
    return Dem_QuerySelection(0xb8u, ClientId, FALSE);
}

Std_ReturnType Dem_GetDTCSelectionResultForClearDTC(uint8 ClientId)
{
    return Dem_QuerySelection(0xbbu, ClientId, TRUE);
}

#ifdef AOSAR_DEM_FDC_MAXIMA
/* SWS_Dem_00791, 00795. Compare before converting negative samples. */
void Dem_ObserveFdc(uint32 index, sint8 value)
{
    if (value > 0) {
        const uint8 positive = (uint8)value;
        Dem_HistoryType *state = &Dem_History[index];
        if (positive > state->CycleMax) {
            state->CycleMax = positive;
        }
        if (positive > state->ClearMax) {
            state->ClearMax = positive;
        }
    }
}
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */

/* SWS_Dem_00672. A failed monitor contributes no current sample but
 * its earlier successful observations can still supply either peak. */
Dem_DtcFdcType Dem_DtcFdc(uint32 dtc)
{
    Dem_DtcFdcType result = { 0 };
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == dtc) {
            sint8 value;
            if ((Dem_GetFaultDetectionCounter(link->EventId, &value) == E_OK) &&
                (!result.Valid || (value > result.Current))) {
                result.Current = value;
                result.Valid = TRUE;
            }
#ifdef AOSAR_DEM_FDC_MAXIMA
            const Dem_HistoryType *state = &Dem_History[link->EventIndex];
            if (state->CycleMax > result.CycleMax) {
                result.CycleMax = state->CycleMax;
            }
            if (state->ClearMax > result.ClearMax) {
                result.ClearMax = state->ClearMax;
            }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
        }
    }
    return result;
}

/* SWS_Dem_01049, 00657. Apply the origin mask after combination. */
boolean Dem_DtcStatus(uint32 dtc, uint8 *status)
{
    uint8 combined;
    const boolean mapped = Dem_Combined(dtc, &combined);
    *status = combined & Aosar_DemMemories[Dem_MemoryOf(dtc)].StatusMask;
    return mapped;
}

/* A group is valid for clear, but not for single-code reads. */
static Std_ReturnType Dem_CheckSingle(uint8 api, uint8 client, boolean provided)
{
    if (!Dem_Client(api, client)) {
        return E_NOT_OK;
    }
    if (!provided) {
        Dem_Error(api, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        return DEM_BUSY;
    }
    if (Dem_Selected.Result != E_OK) {
        return Dem_Selection(api);
    }
    return (Dem_Selected.Dtc == (AOSAR_DEM_DTC_COUNT)) ? DEM_WRONG_DTC : E_OK;
}

#ifdef AOSAR_DEM_DTC_SUPPRESSION
static uint8 Dem_HiddenMask(uint32 dtc)
{
    return (uint8)(1u << (dtc % 8u));
}

static boolean Dem_ExplicitSuppression(uint32 dtc)
{
    return (Dem_Hidden[dtc / 8u] & Dem_HiddenMask(dtc)) != 0u;
}

/* SWS_Dem_01102. Do not touch the event, record lock or stored data. */
Std_ReturnType Dem_SetDTCSuppression(uint8 ClientId, boolean SuppressionStatus)
{
    const Std_ReturnType result = Dem_CheckSingle(0x33u, ClientId, TRUE);
    if (result == E_OK) {
        const uint32 dtc = Dem_Selected.Dtc;
        const uint8 mask = Dem_HiddenMask(dtc);
        if (SuppressionStatus) {
            Dem_Hidden[dtc / 8u] |= mask;
        } else {
            Dem_Hidden[dtc / 8u] &= (0xffu ^ mask);
        }
    }
    return result;
}

Std_ReturnType Dem_GetDTCSuppression(uint8 ClientId, boolean *SuppressionStatus)
{
    const Std_ReturnType result =
        Dem_CheckSingle(0xbcu, ClientId, SuppressionStatus != NULL_PTR);
    if (result == E_OK) {
        /* SWS_Dem_01307. Only the client-controlled state is observable. */
        *SuppressionStatus = Dem_ExplicitSuppression(Dem_Selected.Dtc);
    }
    return result;
}
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */

#ifdef DEM_HAS_HIDDEN_DTCS
/* SWS_Dem_00915. Clearing explicit suppression cannot make a DTC
 * visible when the variant has excluded every member. */
boolean Dem_DtcSuppressed(uint32 dtc)
{
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    if (Dem_AvailableMembers[dtc] == 0u) {
        return TRUE;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_UNAVAILABLE_DTC_COUNT
    if (Dem_UnavailableDtc(dtc)) {
        return TRUE;
    }
#endif /* defined(AOSAR_DEM_UNAVAILABLE_DTC_COUNT) */
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    return Dem_ExplicitSuppression(dtc);
#else
    return FALSE;
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
}
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */

static Std_ReturnType Dem_SingleDtc(uint8 api, uint8 client, boolean provided)
{
    const Std_ReturnType result = Dem_CheckSingle(api, client, provided);
#ifdef DEM_HAS_HIDDEN_DTCS
    if ((result == E_OK) && Dem_DtcSuppressed(Dem_Selected.Dtc)) {
        return DEM_WRONG_DTC;
    }
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */
    return result;
}

Std_ReturnType Dem_GetSeverityOfDTC(Dem_DTCSeverityType *DTCSeverity,
                                    uint8 ClientId)
{
    const Std_ReturnType result =
        Dem_SingleDtc(0x0eu, ClientId, DTCSeverity != NULL_PTR);
    if (result == E_OK) {
        *DTCSeverity = Dem_Severity(Dem_Selected.Dtc);
    }
    return result;
}

Std_ReturnType Dem_GetFunctionalUnitOfDTC(uint8 ClientId,
                                          uint8 *DTCFunctionalUnit)
{
    const Std_ReturnType result =
        Dem_SingleDtc(0x34u, ClientId, DTCFunctionalUnit != NULL_PTR);
    if (result == E_OK) {
        *DTCFunctionalUnit = Dem_FunctionalUnit(Dem_Selected.Dtc);
    }
    return result;
}

Std_ReturnType Dem_GetStatusOfDTC(uint8 ClientId, uint8 *DTCStatus)
{
    const Std_ReturnType result =
        Dem_SingleDtc(0x15u, ClientId, DTCStatus != NULL_PTR);
    if (result != E_OK) {
        return result;
    }
    uint8 status;
    if (!Dem_DtcStatus(Dem_Selected.Dtc, &status)) {
        return DEM_NO_SUCH_ELEMENT;
    }
    *DTCStatus = status;
    return E_OK;
}

static Aosar_DemAgingStatusType Dem_EntryAging(uint32 dtc, boolean stored)
{
    Aosar_DemAgingStatusType result = { stored, 0u, 255u };
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const uint32 i = Dem_AgingIndex(dtc);
    if (i < (AOSAR_DEM_DTC_AGING_COUNT)) {
        result.Up = Dem_Aging[i].Count;
        /* The validated count never exceeds the byte-sized threshold. */
        result.Down = (uint8)(Aosar_DemAgingDtcs[i].Threshold - result.Up);
    }
#else
    (void)dtc;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    return result;
}

Std_ReturnType Aosar_Dem_GetAging(Aosar_DemAgingStatusType *Status)
{
    uint8 bits;
    if (Status == NULL_PTR) {
        return E_NOT_OK;
    }
    if (Dem_GetStatusOfDTC(0u, &bits) != E_OK) {
        return E_NOT_OK;
    }
    const uint32 dtc = Dem_Selected.Dtc;
    *Status = Dem_EntryAging(dtc, Dem_Stored(dtc));
    return E_OK;
}

#if defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) || \
    defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
/* SWS_Dem_00463. A failed reader may have written a partial value.
 * Copy only its declared width and replace all of it on failure. */
static void Dem_CopySample(Std_ReturnType result, const uint8 *sample,
                           uint8 width, uint8 *data, uint8 api)
{
    if (result != E_OK) {
        (void)Det_ReportRuntimeError(DEM_MODULE_ID, 0u, api,
                                     DEM_E_NODATAAVAILABLE);
    }
    for (uint32 i = 0u; i < width; ++i) {
        data[i] = (result == E_OK) ? sample[i] : 0xffu;
    }
}

#if ((DEM_PLAIN_FRAMES) > 0u) || ((DEM_PLAIN_READERS) > 0u)
static void Dem_Sample(Dem_DataReaderType read, uint8 width, uint8 *data,
                       uint8 api)
{
    uint8 sample[255] = { 0u };
    Std_ReturnType result = E_NOT_OK;
    if (read != NULL) {
        result = read(sample);
    }
    Dem_CopySample(result, sample, width, data, api);
}
#endif /* Ordinary readers */

#ifdef DEM_MONITOR_READERS
/* FDC and the first qualified failure can come from different reports.
 * Both TFTOC and pending use the latter on their rising edge. */
static Dem_MonitorDataType Dem_TriggerWord(uint32 dtc, boolean threshold)
{
    const uint32 slot = Dem_WordSlot(dtc);
    if (slot >= (AOSAR_DEM_MONITOR_DATA_COUNT)) {
        return 0u;
    }
    return threshold ? Dem_FdcWord[slot] : Dem_PendingWord[slot];
}

static void Dem_SampleMonitor(Dem_MonitorReaderType read,
                              Dem_MonitorDataType word, uint8 width,
                              uint8 *data, uint8 api)
{
    uint8 sample[255] = { 0u };
    Std_ReturnType result = E_NOT_OK;
    if (read != NULL) {
        result = read(sample, word);
    }
    Dem_CopySample(result, sample, width, data, api);
}
#endif /* defined(DEM_MONITOR_READERS) */
#endif /* External readers */

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
/* The lower bound also counts monitor readers preceding the frame.
 * Removing those rows gives the index in the ordinary reader list. */
static uint32 Dem_FirstMonitorReader(uint32 first)
{
    uint32 low = 0u;
    uint32 high = AOSAR_DEM_FREEZE_MONITOR_COUNT;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemFreezeMonitorIndices[mid] < first) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    return low;
}
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */

static void Dem_ReadSample(uint32 dtc, uint32 first, uint8 *data, uint8 trigger,
                           uint8 api)
{
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
    uint32 monitor = Dem_FirstMonitorReader(first);
    /* SWS_Dem_01331. Explicit prestorage has no initiating report. */
    const Dem_MonitorDataType word =
        (trigger != 0u) ? Dem_TriggerWord(dtc, trigger == DEM_FRAME_THRESHOLD)
                        : 0u;
#else
    (void)trigger;
    const uint32 monitor = 0u;
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
    for (uint32 row = first;
         (row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) &&
         (Aosar_DemFreezeElements[row].DtcIndex == dtc);
         ++row) {
        const uint32 offset = (uint32)Aosar_DemFreezeElements[row].Offset -
                              Aosar_DemFreezeElements[first].Offset;
        const uint8 width = Aosar_DemFreezeElements[row].Size;
#ifdef AOSAR_DEM_FREEZE_MONITOR_COUNT
        if ((monitor < (AOSAR_DEM_FREEZE_MONITOR_COUNT)) &&
            (Aosar_DemFreezeMonitorIndices[monitor] == row)) {
            Dem_SampleMonitor(Dem_FrameMonitorReaders[monitor], word, width,
                              &data[offset], api);
            ++monitor;
            continue;
        }
#endif /* defined(AOSAR_DEM_FREEZE_MONITOR_COUNT) */
#if (DEM_PLAIN_FRAMES) > 0u
        Dem_Sample(Dem_FrameReaders[row - monitor], width, &data[offset], api);
#endif /* Ordinary frame readers */
    }
}

#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
Std_ReturnType Dem_PrestoreFreezeFrame(Dem_EventIdType EventId)
{
    const uint32 event = Dem_Event(0x06u, EventId, FALSE);
    if (event == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if (Dem_PrestoreIndex(EventId) == (AOSAR_DEM_PRESTORE_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    uint32 slot = Dem_PrestoreSlot(event + 1u);
    if (slot == (AOSAR_DEM_PRESTORE_SLOTS)) {
        slot = Dem_PrestoreSlot(0u);
        if (slot == (AOSAR_DEM_PRESTORE_SLOTS)) {
            return E_NOT_OK;
        }
    }
    const uint32 dtc = Dem_EventDtc(event);
    const uint32 first = Dem_FrameStart(dtc);
    if ((first == (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) ||
        (Aosar_DemFreezeElements[first].DtcIndex != dtc)) {
        return E_NOT_OK;
    }
    Dem_PrestoreType *sample = &Dem_Prestored[slot];
    /* Preserve the last committed records until all readers return. */
    sample->Owner = (uint16)(event + 1u);
    sample->Dtc = (uint16)dtc;
    sample->Expired = FALSE;
    sample->Allowed = 0xffu;
    const uint32 previous = Dem_Capturing;
    Dem_Capturing = dtc + 1u;
    Dem_ReadSample(dtc, first, sample->Data, 0u, 0x06u);
    Dem_Capturing = previous;
    return E_OK;
}

Std_ReturnType Dem_ClearPrestoredFreezeFrame(Dem_EventIdType EventId)
{
    const uint32 event = Dem_Event(0x07u, EventId, FALSE);
    if (event == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    const uint32 slot = Dem_PrestoreSlot(event + 1u);
    if (slot == (AOSAR_DEM_PRESTORE_SLOTS)) {
        return E_NOT_OK;
    }
    Dem_Prestored[slot].Owner = 0u;
    return E_OK;
}

/* Match a repeated trigger to its position in the task batch. */
static boolean Dem_MatchesSample(const Dem_PrestoreType *candidate,
                                 uint8 trigger, uint32 ordinal)
{
    const Dem_UpdateType *sample = &Dem_Pending[candidate->Owner - 1u];
    if ((sample->Triggers & candidate->Allowed & trigger) == 0u) {
        return FALSE;
    }
#ifdef DEM_COUNT_RISES
    if (trigger == DEM_UDS_STATUS_TF) {
        return ordinal == sample->Rise;
    }
#endif /* defined(DEM_COUNT_RISES) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (trigger == DEM_FRAME_EVERY) {
        return ordinal == sample->Failure;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    return ordinal == 1u;
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

static void Dem_SampleFrame(uint32 dtc, uint32 first, uint32 shift,
                            uint8 trigger, uint32 ordinal, uint8 api)
{
    uint8 *data = &Dem_FrameData[Aosar_DemFreezeElements[first].Offset + shift];
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
    Dem_DataUpdated = TRUE;
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        Dem_PrestoreType *sample = &Dem_Prestored[i];
        if ((sample->Owner != 0u) && (sample->Dtc == dtc) &&
            Dem_MatchesSample(sample, trigger, ordinal)) {
            const uint32 width =
                Dem_FrameWidth(dtc, Dem_FrameOffset(dtc + 1u) -
                                        Aosar_DemFreezeElements[first].Offset);
            for (uint32 j = 0u; j < width; ++j) {
                data[j] = sample->Data[j];
            }
            /* All matching records can still borrow the bytes. An
             * immediate write must retire the saved candidate now. */
            sample->Expired = TRUE;
            return;
        }
    }
#else
    (void)ordinal;
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
    Dem_ReadSample(dtc, first, data, trigger, api);
}

#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
/* Only TF can rise multiple times before the serial task drains reports.
 * Preserve transient failures even if a later pass cleared the final bit. */
static uint8 Dem_FrameTriggers(uint32 dtc)
{
    const Dem_TripType *trip = &Dem_Trips[dtc];
    const uint8 mask =
        DEM_UDS_STATUS_TFTOC | DEM_UDS_STATUS_PDTC | DEM_UDS_STATUS_CDTC;
    uint8 triggers = trip->After & (0xffu ^ trip->Before) & mask;
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    /* SWS_Dem_01351. The UDS transition remains visible to readers. */
    if (trip->BlockedCycleEdge) {
        triggers &= (0xffu ^ DEM_UDS_STATUS_TFTOC);
    }
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
    if ((trip->Flags & DEM_TRIP_RISE) != 0u) {
        triggers |= DEM_UDS_STATUS_TF;
    }
    if (trip->Failures != 0u) {
        triggers |= DEM_FRAME_EVERY;
    }
#ifdef DEM_FRAME_FDC
    if (((trip->Flags & DEM_TRIP_FDC) != 0u) && !Dem_FdcCaptured[dtc]) {
        triggers |= DEM_FRAME_THRESHOLD;
    }
#endif /* defined(DEM_FRAME_FDC) */
    return triggers;
}

/* SWS_Dem_00797, 00803 and 00804. Never infer presence from the slot
 * number. A later configured record can become valid before the first. */
static void Dem_SampleRecords(uint32 dtc, uint8 triggers, uint32 ordinal,
                              uint8 api)
{
    const uint32 begin = Dem_RecordStart(dtc);
    const uint32 end = Dem_RecordStart(dtc + 1u);
    const uint32 first = Dem_FrameStart(dtc);
    if ((begin == end) || (first == (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) ||
        (Aosar_DemFreezeElements[first].DtcIndex != dtc)) {
        return;
    }
    const uint32 span =
        Dem_FrameOffset(dtc + 1u) - Aosar_DemFreezeElements[first].Offset;
    const uint32 width = span / (end - begin);
    Dem_Capturing = dtc + 1u;
    for (uint32 i = begin; i < end; ++i) {
        const Aosar_DemFreezeRecordType *record = &Aosar_DemFreezeRecords[i];
        if (((record->Trigger & triggers) != 0u) &&
            (record->Update || !Dem_FramePresent[i])) {
            Dem_SampleFrame(dtc, first, (i - begin) * width, record->Trigger,
                            ordinal, api);
#ifdef DEM_FRAME_FDC
            /* SWS_Dem_00799 and 01068. A rejected allocation consumes
             * no sample. All matching rows share this cycle gate. */
            if (record->Trigger == DEM_FRAME_THRESHOLD) {
                Dem_FdcCaptured[dtc] = TRUE;
            }
#endif /* defined(DEM_FRAME_FDC) */
            if (!Dem_FramePresent[i]) {
                Dem_FramePresent[i] = TRUE;
                ++Dem_FrameCount[dtc];
            }
        }
    }
    Dem_Capturing = 0u;
}
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */

/* SWS_Dem_00461, SWS_Dem_00585. Append in report order. Once full,
 * only a multi-record DTC replaces its last sample. */
void Dem_Capture(uint32 dtc, uint8 api)
{
    if (Dem_RecordLocked(dtc)) {
        return;
    }
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        Dem_SampleRecords(dtc, Dem_FrameTriggers(dtc), 1u, api);
        return;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    const uint32 first = Dem_FrameStart(dtc);
    const uint8 limit = Dem_FrameLimit(dtc);
    if ((first == (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) ||
        (Aosar_DemFreezeElements[first].DtcIndex != dtc) ||
        ((limit == 1u) && (Dem_FrameCount[dtc] != 0u))) {
        return;
    }
    uint32 samples = 1u;
    uint32 width = 0u;
#ifdef AOSAR_DEM_FREEZE_MULTIPLE
    if (limit > 1u) {
        samples = Dem_Trips[dtc].Rises;
        width = Dem_FrameWidth(dtc, Dem_FrameOffset(dtc + 1u) -
                                        Aosar_DemFreezeElements[first].Offset);
    }
#endif /* defined(AOSAR_DEM_FREEZE_MULTIPLE) */
    Dem_Capturing = dtc + 1u;
    for (uint32 i = 0u; i < samples; ++i) {
        const uint8 count = Dem_FrameCount[dtc];
        const uint32 slot =
            (count < limit) ? (uint32)count : ((uint32)limit - 1u);
        Dem_SampleFrame(dtc, first, slot * width, DEM_UDS_STATUS_TF, i + 1u,
                        api);
        Dem_FrameCount[dtc] = (uint8)(slot + 1u);
    }
    Dem_Capturing = 0u;
}

/* SWS_Dem_00479. Translate the public number to a one-based slot.
 * Zero is not a record in the non-OBD profile. */
static uint8 Dem_FrameSlot(uint32 dtc, uint8 number)
{
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        const uint32 begin = Dem_RecordStart(dtc);
        const uint32 end = Dem_RecordStart(dtc + 1u);
        for (uint32 i = begin; i < end; ++i) {
            if ((Aosar_DemFreezeRecords[i].RecordNumber == number) &&
                Dem_FramePresent[i]) {
                return (uint8)((i - begin) + 1u);
            }
        }
        return 0u;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    const uint8 count = Dem_FrameCount[dtc];
    const uint8 slot = (number == 0xffu) ? count : number;
    return (slot <= count) ? slot : 0u;
}

/* SWS_Dem_00991. PreInit ensures each DID occupies one contiguous span. */
static Std_ReturnType Dem_ReadFrame(uint32 dtc, uint8 number, uint16 id,
                                    uint8 *data, uint16 *size)
{
    if (Dem_Capturing == (dtc + 1u)) {
        return E_NOT_OK;
    }
    if ((number == 0xffu) && (Aosar_DemMemories[Dem_MemoryOf(dtc)].Numeration ==
                              AOSAR_DEM_FF_RECNUM_CONFIGURED)) {
        return E_NOT_OK;
    }
    const uint8 record = Dem_FrameSlot(dtc, number);
    if (record == 0u) {
        return DEM_NO_SUCH_ELEMENT;
    }
    const uint32 first = Dem_FrameStart(dtc);
    uint32 row = first;
    uint32 length = 0u;
    uint32 offset = 0u;
    while ((row < (AOSAR_DEM_FREEZE_ELEMENT_COUNT)) &&
           (Aosar_DemFreezeElements[row].DtcIndex == dtc)) {
        const Aosar_DemFreezeElementType *item = &Aosar_DemFreezeElements[row];
        if (item->DataId == id) {
            if (length == 0u) {
                offset = item->Offset;
            }
            length += item->Size;
        }
        ++row;
    }
    if (length == 0u) {
        return DEM_NO_SUCH_ELEMENT;
    }
    if (length > *size) {
        return DEM_BUFFER_TOO_SMALL;
    }
#if defined(AOSAR_DEM_FREEZE_MULTIPLE) || defined(AOSAR_DEM_FREEZE_RECORD_COUNT)
    if (record > 1u) {
        const uint32 width =
            Dem_FrameWidth(dtc, Dem_FrameOffset(dtc + 1u) -
                                    Aosar_DemFreezeElements[first].Offset);
        offset += ((uint32)record - 1u) * width;
    }
#endif /* Multiple calculated or configured records */
    for (uint32 i = 0u; i < length; ++i) {
        data[i] = Dem_FrameData[offset + i];
    }
    *size = (uint16)length;
    return E_OK;
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

Std_ReturnType Dem_GetEventFreezeFrameDataEx(Dem_EventIdType EventId,
                                             uint8 RecordNumber, uint16 DataId,
                                             uint8 *DestBuffer, uint16 *BufSize)
{
    const uint32 event = Dem_Event(0x6eu, EventId, FALSE);
    if (event == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if ((DestBuffer == NULL_PTR) || (BufSize == NULL_PTR)) {
        Dem_Error(0x6eu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    const uint32 dtc = Dem_EventDtc(event);
    if ((dtc < (AOSAR_DEM_DTC_COUNT)) && (RecordNumber != 0u)) {
        return Dem_ReadFrame(dtc, RecordNumber, DataId, DestBuffer, BufSize);
    }
#else
    (void)RecordNumber;
    (void)DataId;
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
    return DEM_NO_SUCH_ELEMENT;
}

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
/* SWS_Dem_00282, 00468. Internal values never occupy sample bytes. */
static void Dem_SampleExternal(uint32 record, uint8 api)
{
    const Aosar_DemExternalRecordType *cfg = &Aosar_DemExternalRecords[record];
    uint32 offset = cfg->Offset;
    const uint32 end = (uint32)cfg->First + Dem_RecordLength(cfg->First);
    Dem_ReadingRecord = record + 1u;
    for (uint32 i = cfg->First; i < end; ++i) {
        const uint32 kind = Aosar_DemExtendedElements[i].Element;
        if (Dem_ReaderElement(kind)) {
            const uint32 reader = kind - DEM_EXT_FIRST_READER;
            const uint8 width = Aosar_DemExternalSizes[reader];
#ifdef AOSAR_DEM_EXTERNAL_MONITOR_COUNT
            if (Dem_UsesMonitor(reader)) {
                const uint32 dtc =
                    Aosar_DemExtendedElements[cfg->First].DtcIndex;
                const Dem_MonitorDataType word =
                    Dem_TriggerWord(dtc, cfg->Trigger == DEM_EXT_THRESHOLD);
                Dem_SampleMonitor(Dem_MonitorReaders[reader - DEM_PLAIN_READERS],
                                  word, width, &Dem_ExternalData[offset], api);
                offset += width;
                continue;
            }
#endif /* defined(AOSAR_DEM_EXTERNAL_MONITOR_COUNT) */
#if (DEM_PLAIN_READERS) > 0u
            Dem_Sample(Dem_ExternalReaders[reader], width,
                       &Dem_ExternalData[offset], api);
            offset += width;
#endif /* Ordinary external readers */
        }
    }
    Dem_ExternalPresent[record] = TRUE;
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
    Dem_DataUpdated = TRUE;
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
    if (cfg->Trigger == DEM_EXT_THRESHOLD) {
        Dem_ExternalFdc[Aosar_DemExtendedElements[cfg->First].DtcIndex] = TRUE;
    }
    Dem_ReadingRecord = 0u;
}

static uint8 Dem_ExternalTriggers(uint32 dtc)
{
    const Dem_TripType *trip = &Dem_Trips[dtc];
    uint8 external = trip->After & (0xffu ^ trip->Before) &
                     (DEM_UDS_STATUS_PDTC | DEM_UDS_STATUS_CDTC);
    if ((trip->Flags & DEM_TRIP_RISE) != 0u) {
        external |= DEM_UDS_STATUS_TF;
    }
    if (((trip->Flags & DEM_TRIP_FDC) != 0u) && !Dem_ExternalFdc[dtc]) {
        external |= DEM_EXT_THRESHOLD;
    }
    return external;
}

/* SWS_Dem_01070. A falling TF needs an existing entry. Count falls from
 * the combined TF edges, excluding any initial fall before admission. */
static void Dem_CaptureExternal(uint32 dtc, uint8 triggers, boolean resident,
                                uint8 api)
{
    const Dem_TripType *trip = &Dem_Trips[dtc];
    uint32 falls = trip->Rises;
    if (resident && ((trip->Before & DEM_UDS_STATUS_TF) != 0u)) {
        ++falls;
    }
    if ((falls != 0u) && ((trip->After & DEM_UDS_STATUS_TF) != 0u)) {
        --falls;
    }
    const uint32 end = Dem_ExternalStart(dtc + 1u);
    for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
        const Aosar_DemExternalRecordType *cfg = &Aosar_DemExternalRecords[i];
        uint32 count = 0u;
        if (cfg->Trigger == DEM_EXT_PASSED) {
            count = falls;
        } else if ((cfg->Trigger & triggers) != 0u) {
            count = (cfg->Trigger == DEM_UDS_STATUS_TF) ? trip->Rises : 1u;
        } else {
            /* No edge for this record. */
        }
        /* Only a synchronous first write can have sampled a new row.
         * Further TF edges and all subsequent falls wait for shutdown. */
        const uint32 done = (!resident && Dem_ExternalPresent[i]) ? 1u : 0u;
        for (uint32 j = done;
             (j < count) && (cfg->Update || !Dem_ExternalPresent[i]); ++j) {
            Dem_SampleExternal(i, api);
        }
    }
}
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */

/* Keep an empty selection empty even if a failure creates an entry. */
static boolean Dem_RecordResident(uint32 dtc)
{
    return Dem_RecordLocked(dtc) ? Dem_Selected.Resident : Dem_Stored(dtc);
}

#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
/* SWS_Dem_01216. Validation guarantees an exact key, including for ID 0. */
static void Dem_AssociatedBytes(uint32 dtc, uint8 *bytes)
{
    uint32 low = 0u;
    uint32 high = (AOSAR_DEM_ASSOCIATED_ID_COUNT) - 1u;
    while (low < high) {
        const uint32 mid = low + ((high - low) / 2u);
        if (Aosar_DemAssociatedIds[mid].DtcIndex < dtc) {
            low = mid + 1u;
        } else {
            high = mid;
        }
    }
    const uint32 value = Aosar_DemAssociatedIds[low].Value;
    /* The validated switch puts the high byte at 1 for little endian. */
    const uint32 msb = AOSAR_DEM_ASSOCIATED_ID_LITTLE_ENDIAN;
    bytes[msb] = (uint8)(value >> 8u);
    bytes[1u - msb] = (uint8)(value & 0xffu);
}
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */

#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
/* SWS_Dem_01216. Serialize the integer independently of host byte order. */
static void Dem_WriteWord(Dem_MonitorDataType value, uint8 *bytes)
{
#if (AOSAR_DEM_MONITOR_DATA_LITTLE_ENDIAN) == STD_ON
    bytes[0] = (uint8)(value & 0xffu);
    bytes[1] = (uint8)((value >> 8u) & 0xffu);
    bytes[2] = (uint8)((value >> 16u) & 0xffu);
    bytes[3] = (uint8)(value >> 24u);
#else
    bytes[0] = (uint8)(value >> 24u);
    bytes[1] = (uint8)((value >> 16u) & 0xffu);
    bytes[2] = (uint8)((value >> 8u) & 0xffu);
    bytes[3] = (uint8)(value & 0xffu);
#endif /* Monitor data byte order */
}
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */

/* A null destination measures a resident record without sampling it.
 * A single record has at most 255 elements of at most 255 bytes each. */
static Std_ReturnType Dem_ReadExtended(uint32 start, uint32 rows, uint8 *data,
                                       uint16 *size, boolean header)
{
    const uint32 dtc = Aosar_DemExtendedElements[start].DtcIndex;
    uint32 length = rows;
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    const uint32 record = Dem_ExternalIndex(start);
    uint32 offset = 0u;
    if ((record < (AOSAR_DEM_EXTERNAL_RECORD_COUNT)) &&
        (Aosar_DemExternalRecords[record].First == start)) {
        if (Dem_ReadingRecord == (record + 1u)) {
            return E_NOT_OK;
        }
        if (!Dem_ExternalPresent[record]) {
            return DEM_NO_SUCH_ELEMENT;
        }
        offset = Aosar_DemExternalRecords[record].Offset;
        for (uint32 i = 0u; i < rows; ++i) {
            const uint32 kind = Aosar_DemExtendedElements[start + i].Element;
            if (Dem_ReaderElement(kind)) {
                length +=
                    (uint32)
                        Aosar_DemExternalSizes[kind - DEM_EXT_FIRST_READER] -
                    1u;
            }
        }
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    boolean hasId = FALSE;
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    boolean hasWords = FALSE;
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#if defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) || \
    defined(AOSAR_DEM_MONITOR_DATA_COUNT)
    /* Account for bytes beyond the first byte of each internal element. */
    for (uint32 i = 0u; i < rows; ++i) {
        const uint32 kind = Aosar_DemExtendedElements[start + i].Element;
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
        if (kind == DEM_EXT_ASSOCIATED_ID) {
            hasId = TRUE;
            ++length;
        }
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
        if (Dem_WordElement(kind)) {
            hasWords = TRUE;
            length += 3u;
        }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
    }
#endif /* Multi-byte internal elements */
    if (header) {
        ++length;
    }
    if (data == NULL_PTR) {
        *size = (uint16)length;
        return E_OK;
    }
    if (length > *size) {
        return DEM_BUFFER_TOO_SMALL;
    }
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    Dem_MonitorDataType words[2] = { 0u, 0u };
    if (hasWords) {
        const uint32 slot = Dem_WordSlot(dtc);
        if (slot >= (AOSAR_DEM_MONITOR_DATA_COUNT)) {
            return E_NOT_OK;
        }
        words[0] = Dem_Words[slot][0];
        words[1] = Dem_Words[slot][1];
    }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
    uint8 associated[2] = { 0u, 0u };
    if (hasId) {
        Dem_AssociatedBytes(dtc, associated);
    }
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
    /* SWS_Dem_00817: internal values remain live. */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    const Dem_CycleCountsType *counts = Dem_CycleCounts(dtc);
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
    const Aosar_DemAgingStatusType age = Dem_EntryAging(dtc, TRUE);
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
    uint8 firstActive = age.Up;
    boolean checkCycle = (firstActive == 0u);
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
    uint8 values[DEM_EXT_LAST + 1u] = {
        [DEM_EXT_AGING_UP] = age.Up,
        [DEM_EXT_AGING_DOWN] = age.Down,
        [DEM_EXT_OVERFLOW] = Dem_Overflow(Dem_MemoryOf(dtc)) ? 1u : 0u,
#ifdef AOSAR_DEM_OCCURRENCE
        [DEM_EXT_OCCURRENCE] = Dem_Occurrence(dtc),
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        [DEM_EXT_PRIORITY] = Dem_Priority(dtc)
    };
#if defined(AOSAR_DEM_CURRENT_FDC) || defined(AOSAR_DEM_FDC_MAXIMA)
    /* SWS_Dem_01045, 01084, 00818, 00819. Determine what the whole record
     * needs before sampling. A peak-only read needs no valid live byte. */
    boolean current = FALSE;
    boolean maxima = FALSE;
    for (uint32 i = 0u; i < rows; ++i) {
        const uint8 kind = Aosar_DemExtendedElements[start + i].Element;
        if (kind == DEM_EXT_CURRENT_FDC) {
            current = TRUE;
        }
#ifdef AOSAR_DEM_FDC_MAXIMA
        if (kind >= DEM_EXT_CYCLE_MAX) {
            maxima = TRUE;
        }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
    }
    Dem_DtcFdcType sample = { 0 };
    if (current || maxima) {
        sample = Dem_DtcFdc(dtc);
        if (current && !sample.Valid) {
            return E_NOT_OK;
        }
        values[DEM_EXT_CURRENT_FDC] = (uint8)sample.Current;
    }
#endif /* Current FDC or maxima */
    uint32 pos = 0u;
    if (header) {
        data[0] = Aosar_DemExtendedElements[start].RecordNumber;
        pos = 1u;
    }
    for (uint32 i = 0u; i < rows; ++i) {
        const uint32 kind = Aosar_DemExtendedElements[start + i].Element;
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
        if (Dem_ReaderElement(kind)) {
            const uint32 width =
                Aosar_DemExternalSizes[kind - DEM_EXT_FIRST_READER];
            for (uint32 j = 0u; j < width; ++j) {
                data[pos] = Dem_ExternalData[offset];
                ++offset;
                ++pos;
            }
            continue;
        }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
        /* SWS_Dem_01334 and 01314. Both words come from the same report. */
        if (Dem_WordElement(kind)) {
            Dem_WriteWord(words[kind - DEM_EXT_MONITOR_0], &data[pos]);
            pos += 4u;
            continue;
        }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_ASSOCIATED_ID_COUNT
        if (kind == DEM_EXT_ASSOCIATED_ID) {
            data[pos] = associated[0];
            data[pos + 1u] = associated[1];
            pos += 2u;
            continue;
        }
#endif /* defined(AOSAR_DEM_ASSOCIATED_ID_COUNT) */
#ifdef AOSAR_DEM_AGING_FIRST_ACTIVE
        if (kind == DEM_EXT_FIRST_ACTIVE) {
            /* SWS_Dem_01219. Check the unmasked combined status once per
             * record. The adjusted byte never advances the stored count. */
            if (checkCycle) {
                uint8 bits;
                const uint8 blocked =
                    DEM_UDS_STATUS_TFTOC | DEM_UDS_STATUS_TNCTOC;
                if (Dem_Combined(dtc, &bits) && ((bits & blocked) == 0u)) {
                    firstActive = 1u;
                }
                checkCycle = FALSE;
            }
            data[pos] = firstActive;
            ++pos;
            continue;
        }
#endif /* defined(AOSAR_DEM_AGING_FIRST_ACTIVE) */
#ifdef AOSAR_DEM_SIGNIFICANCE
        if (kind == DEM_EXT_SIGNIFICANCE) {
            /* SWS_Dem_00592. The ECUC enum ordinal is not the wire value. */
            data[pos] = (Dem_Significance(dtc) ==
                         AOSAR_DEM_EVENT_SIGNIFICANCE_FAULT) ? 1u : 0u;
            ++pos;
            continue;
        }
#endif /* defined(AOSAR_DEM_SIGNIFICANCE) */
#ifdef AOSAR_DEM_FDC_MAXIMA
        if (kind >= DEM_EXT_CYCLE_MAX) {
            data[pos] = (kind == DEM_EXT_CLEAR_MAX) ? sample.ClearMax
                                                   : sample.CycleMax;
            ++pos;
            continue;
        }
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
        if (Dem_CycleElement(kind)) {
            if (counts == NULL_PTR) {
                /* Aging released the slot during a protected read. */
                data[pos] = 0u;
#ifdef AOSAR_DEM_TESTED_CYCLES
            } else if (kind == DEM_EXT_TESTED_LAST) {
                data[pos] = counts->TestedLast;
            } else if (kind == DEM_EXT_TESTED_FIRST) {
                data[pos] = counts->TestedFirst;
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
            } else if (kind == DEM_EXT_SINCE_LAST) {
                data[pos] = counts->SinceLast;
            } else if (kind == DEM_EXT_SINCE_FIRST) {
                data[pos] = counts->SinceFirst;
            } else {
                data[pos] = counts->Failed;
            }
            ++pos;
            continue;
        }
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
        data[pos] = values[kind];
        ++pos;
    }
    *size = (uint16)length;
    return E_OK;
}
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

Std_ReturnType Dem_GetEventExtendedDataRecordEx(Dem_EventIdType EventId,
                                                uint8 RecordNumber,
                                                uint8 *DestBuffer,
                                                uint16 *BufSize)
{
    const uint32 event = Dem_Event(0x6du, EventId, FALSE);
    if (event == (AOSAR_DEM_EVENT_COUNT)) {
        return E_NOT_OK;
    }
    if ((DestBuffer == NULL_PTR) || (BufSize == NULL_PTR)) {
        Dem_Error(0x6du, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((RecordNumber == 0u) || (RecordNumber > DEM_EXTENDED_LAST)) {
        Dem_Error(0x6du, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    const uint32 dtc = Dem_EventDtc(event);
    if (dtc < (AOSAR_DEM_DTC_COUNT)) {
        const uint32 start = Dem_ExactRecord(dtc, RecordNumber);
        if ((start < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) &&
            Dem_RecordResident(dtc)) {
            return Dem_ReadExtended(start, Dem_RecordLength(start), DestBuffer,
                                    BufSize, FALSE);
        }
    }
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    return DEM_NO_SUCH_ELEMENT;
}

/* SWS_Dem_00270 and SWS_Dem_00648. One lock per serial client.
 * A repeated disable on the same DTC must not refresh its membership. */
Std_ReturnType Dem_DisableDTCRecordUpdate(uint8 ClientId)
{
    if (!Dem_Client(0x1au, ClientId)) {
        return E_NOT_OK;
    }
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
        return DEM_BUSY;
    }
    if (Dem_Selected.Result == E_NOT_OK) {
        Dem_Error(0x1au, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    if (Dem_Selected.Result != E_OK) {
        return Dem_Selected.Result;
    }
    const uint32 dtc = Dem_Selected.Dtc;
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return DEM_WRONG_DTC;
    }
    if (Dem_Selected.Locked == (AOSAR_DEM_DTC_COUNT)) {
        Dem_Selected.Locked = dtc;
        Dem_Selected.Resident = Dem_Stored(dtc);
        Dem_Selected.Retired = FALSE;
    } else if (!Dem_RecordLocked(dtc)) {
        Dem_Error(0x1au, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    } else {
        /* Already held. */
    }
    return E_OK;
}

Std_ReturnType Dem_EnableDTCRecordUpdate(uint8 ClientId)
{
    if (!Dem_Client(0x1bu, ClientId) ||
        (Dem_Selected.Locked == (AOSAR_DEM_DTC_COUNT))) {
        return E_NOT_OK;
    }
    if (Dem_Selected.Retired) {
        Dem_DropRecords(Dem_Selected.Locked);
    }
    Dem_Selected.Locked = AOSAR_DEM_DTC_COUNT;
    return E_OK;
}

/* SWS_Dem_00595, SWS_Dem_00650. Only this operation and PreInit
 * reset the primary filter. Selecting a DTC uses separate cursors. */
Std_ReturnType Dem_SetFreezeFrameRecordFilter(uint8 ClientId,
                                              Dem_DTCFormatType DTCFormat)
{
    if (!Dem_Client(0x3fu, ClientId)) {
        return E_NOT_OK;
    }
    Dem_Selected.FilterDtc = 0u;
    Dem_Selected.FilterNext = 0u;
    if (DTCFormat != DEM_DTC_FORMAT_UDS) {
        return E_NOT_OK;
    }
    Dem_Selected.FilterNext = 1u;
    return E_OK;
}

static Std_ReturnType Dem_CheckFrameFilter(uint8 api)
{
    if (Dem_Selected.FilterNext == 0u) {
        Dem_Error(api, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    if (Dem_Capturing != 0u) {
        return DEM_PENDING;
    }
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
    return E_OK;
}

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
/* Aged samples held for a locked reader no longer belong to memory. */
static uint8 Dem_PrimaryFrames(uint32 dtc)
{
#ifdef DEM_HAS_HIDDEN_DTCS
    if (Dem_DtcSuppressed(dtc)) {
        return 0u;
    }
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */
    if ((Dem_FrameCount[dtc] == 0u) || (Dem_MemoryOf(dtc) != 0u) ||
        Dem_RecordsRetired(dtc)) {
        return 0u;
    }
    return Dem_FrameCount[dtc];
}

/* A configured slot may be absent even before the first stored one.
 * Calculated slots form a dense prefix, including record 255. */
static uint8 Dem_FilteredNumber(uint32 dtc)
{
    const uint8 count = Dem_PrimaryFrames(dtc);
    const uint16 next = Dem_Selected.FilterNext;
    if (count == 0u) {
        return 0u;
    }
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        const uint32 base = Dem_RecordStart(dtc);
        const uint32 end = Dem_RecordStart(dtc + 1u);
        for (uint32 i = base + next - 1u; i < end; ++i) {
            if (Dem_FramePresent[i]) {
                Dem_Selected.FilterNext = (uint16)(i - base + 2u);
                return Aosar_DemFreezeRecords[i].RecordNumber;
            }
        }
        return 0u;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    if (next > count) {
        return 0u;
    }
    ++Dem_Selected.FilterNext;
    return (uint8)next;
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

Std_ReturnType
Dem_GetNumberOfFreezeFrameRecords(uint8 ClientId,
                                  uint16 *NumberOfFilteredRecords)
{
    if (!Dem_Client(0x5au, ClientId)) {
        return E_NOT_OK;
    }
    if (NumberOfFilteredRecords == NULL_PTR) {
        Dem_Error(0x5au, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    const Std_ReturnType result = Dem_CheckFrameFilter(0x5au);
    if (result == E_OK) {
        uint32 count = 0u;
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
        for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
            count += Dem_PrimaryFrames(i);
        }
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
        /* Every stored record owns at least one of at most 65535 bytes. */
        *NumberOfFilteredRecords = (uint16)count;
    }
    return result;
}

Std_ReturnType Dem_GetNextFilteredRecord(uint8 ClientId, uint32 *DTC,
                                         uint8 *RecordNumber)
{
    if (!Dem_Client(0x3au, ClientId)) {
        return E_NOT_OK;
    }
    if ((DTC == NULL_PTR) || (RecordNumber == NULL_PTR)) {
        Dem_Error(0x3au, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    const Std_ReturnType result = Dem_CheckFrameFilter(0x3au);
    if (result != E_OK) {
        return result;
    }
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    while (Dem_Selected.FilterDtc < (AOSAR_DEM_DTC_COUNT)) {
        const uint32 dtc = Dem_Selected.FilterDtc;
        const uint8 number = Dem_FilteredNumber(dtc);
        if (number != 0u) {
            *DTC = Aosar_DemDtcs[dtc].Value;
            *RecordNumber = number;
            return E_OK;
        }
        ++Dem_Selected.FilterDtc;
        Dem_Selected.FilterNext = 1u;
    }
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
    return DEM_NO_SUCH_ELEMENT;
}

Std_ReturnType Dem_SelectFreezeFrameData(uint8 ClientId, uint8 RecordNumber)
{
    const Std_ReturnType result = Dem_SingleDtc(0xb9u, ClientId, TRUE);
    if (result == E_OK) {
        Dem_Selected.Frame = RecordNumber;
        Dem_Selected.NextFrame = 1u;
    }
    return result;
}

#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
static boolean Dem_FirstDidElement(uint32 first, uint32 row)
{
    return (row == first) || (Aosar_DemFreezeElements[row].DataId !=
                              Aosar_DemFreezeElements[row - 1u].DataId);
}

/* SWS_Dem_00071. Adjacent elements of one DID share its header.
 * PreInit validates at most 255 rows per DTC and contiguous offsets. */
static void Dem_WriteSnapshot(uint32 first, uint32 end, uint32 shift,
                              uint8 number, uint8 *data)
{
    uint32 pos = 2u;
    uint8 count = 0u;
    data[0] = number;
    for (uint32 i = first; i < end; ++i) {
        const Aosar_DemFreezeElementType *row = &Aosar_DemFreezeElements[i];
        if (Dem_FirstDidElement(first, i)) {
            ++count;
            data[pos] = (uint8)(row->DataId >> 8u);
            data[pos + 1u] = (uint8)(row->DataId & 0xffu);
            pos += 2u;
        }
        for (uint32 j = 0u; j < row->Size; ++j) {
            data[pos] = Dem_FrameData[shift + row->Offset + j];
            ++pos;
        }
    }
    data[1] = count;
}
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */

/* Size covers the whole selection. Next uses the physical slot so
 * configured numbers need not be consecutive or sorted by value. */
static Std_ReturnType Dem_SelectedFrames(uint8 *data, uint32 *size)
{
#ifdef DEM_HAS_HIDDEN_DTCS
    if (Dem_DtcSuppressed(Dem_Selected.Dtc)) {
        return DEM_WRONG_DTC;
    }
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */
    const boolean all = Dem_Selected.Frame == 0xffu;
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    const uint32 dtc = Dem_Selected.Dtc;
    if (Dem_Capturing == (dtc + 1u)) {
        return E_NOT_OK;
    }
    const uint32 first = Dem_FrameStart(dtc);
    const uint32 end = Dem_FrameStart(dtc + 1u);
    if (first < end) {
        uint32 width = 0u;
        uint32 headers = 2u;
        for (uint32 i = first; i < end; ++i) {
            width += Aosar_DemFreezeElements[i].Size;
            if (Dem_FirstDidElement(first, i)) {
                headers += 2u;
            }
        }
        /* Up to 65025 data and 512 header bytes. Never narrow before
         * comparing one whole record with the caller's uint16 capacity. */
        const uint32 length = headers + width;
        if (all && (data == NULL_PTR)) {
            *size = length * Dem_FrameCount[dtc];
            return E_OK;
        }
        const uint32 limit = Dem_FrameLimit(dtc);
        const uint32 start =
            (data == NULL_PTR) ? 0u : ((uint32)Dem_Selected.NextFrame - 1u);
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
        const boolean configured = Dem_ConfiguredFrames(dtc);
        const uint32 base = Dem_RecordStart(dtc);
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
        for (uint32 slot = start; slot < limit; ++slot) {
            uint8 number = (uint8)(slot + 1u);
            boolean stored = slot < Dem_FrameCount[dtc];
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
            if (configured) {
                number = Aosar_DemFreezeRecords[base + slot].RecordNumber;
                stored = Dem_FramePresent[base + slot];
            }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            if (all ? !stored : (number != Dem_Selected.Frame)) {
                continue;
            }
            /* SWS_Dem_00630. An absent single record succeeds once. */
            const uint32 bytes = stored ? length : 0u;
            if (data != NULL_PTR) {
                if (bytes > *size) {
                    return DEM_BUFFER_TOO_SMALL;
                }
                if (stored) {
                    Dem_WriteSnapshot(first, end, slot * width, number, data);
                }
                Dem_Selected.NextFrame = (uint16)(slot + 2u);
            }
            *size = bytes;
            return E_OK;
        }
    }
#else
    (void)size;
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
    return (all && (data == NULL_PTR)) ? E_OK : DEM_NO_SUCH_ELEMENT;
}

Std_ReturnType Dem_GetSizeOfFreezeFrameSelection(uint8 ClientId,
                                                 uint32 *SizeOfFreezeFrame)
{
    if (!Dem_Client(0x1fu, ClientId)) {
        return E_NOT_OK;
    }
    if (SizeOfFreezeFrame == NULL_PTR) {
        Dem_Error(0x1fu, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.NextFrame == 0u) {
        Dem_Error(0x1fu, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint32 total = 0u;
    const Std_ReturnType result = Dem_SelectedFrames(NULL_PTR, &total);
    if (result == E_OK) {
        *SizeOfFreezeFrame = total;
    }
    return result;
}

Std_ReturnType Dem_GetNextFreezeFrameData(uint8 ClientId, uint8 *DestBuffer,
                                          uint16 *BufSize)
{
    if (!Dem_Client(0x1du, ClientId)) {
        return E_NOT_OK;
    }
    if ((DestBuffer == NULL_PTR) || (BufSize == NULL_PTR)) {
        Dem_Error(0x1du, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.NextFrame == 0u) {
        Dem_Error(0x1du, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint32 size = *BufSize;
    const Std_ReturnType result = Dem_SelectedFrames(DestBuffer, &size);
    if (result == E_OK) {
        *BufSize = (uint16)size;
    }
    return result;
}

Std_ReturnType Dem_SelectExtendedDataRecord(uint8 ClientId,
                                            uint8 ExtendedDataNumber)
{
    const Std_ReturnType result = Dem_SingleDtc(0xbau, ClientId, TRUE);
    if (result == E_OK) {
        Dem_Selected.Extended = ExtendedDataNumber;
        Dem_Selected.NextRecord = 1u;
    }
    return result;
}

/* Size scans the whole selection. Only a successful Next moves the cursor.
 * SWS_Dem_00631 distinguishes an empty single record from an invalid one. */
static Std_ReturnType Dem_SelectedRecords(uint8 *data, uint32 *size)
{
#ifdef DEM_HAS_HIDDEN_DTCS
    if (Dem_DtcSuppressed(Dem_Selected.Dtc)) {
        return DEM_WRONG_DTC;
    }
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */
    const uint8 number = Dem_Selected.Extended;
    const boolean all = number == 0xffu;
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
    const boolean obd = (number == 0xfeu) && (Dem_Selected.Memory == 0u);
    uint8 lower = number;
    uint8 last = number;
    if (all) {
        lower = 1u;
        last = DEM_EXTENDED_USER_LAST;
    } else if (obd) {
        lower = 0x90u;
        last = 0x9fu;
    } else {
        /* Single record, including user record 0xFE. */
    }
    if ((data != NULL_PTR) && (Dem_Selected.NextRecord > lower)) {
        lower = Dem_Selected.NextRecord;
    }
    const uint32 dtc = Dem_Selected.Dtc;
    uint32 start = Dem_FirstElement(dtc, lower);
    const boolean stored = Dem_RecordResident(dtc);
    boolean supported = all;
    while (start < (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) {
        const Aosar_DemExtendedElementType *row =
            &Aosar_DemExtendedElements[start];
        if ((row->DtcIndex != dtc) || (row->RecordNumber > last)) {
            break;
        }
        supported = TRUE;
        const uint32 rows = Dem_RecordLength(start);
        /* Only Next supplies a capacity, always from a uint16. */
        uint16 length = (data != NULL_PTR) ? (uint16)*size : 0u;
        const Std_ReturnType result =
            stored ? Dem_ReadExtended(start, rows, data, &length, TRUE)
                   : DEM_NO_SUCH_ELEMENT;
        if (result == E_OK) {
            if (data != NULL_PTR) {
                *size = length;
                Dem_Selected.NextRecord =
                    (uint8)((uint32)row->RecordNumber + 1u);
                return E_OK;
            }
            *size += length;
        } else if (result != DEM_NO_SUCH_ELEMENT) {
            return result;
        } else if ((data != NULL_PTR) && !all && !obd) {
            *size = 0u;
            Dem_Selected.NextRecord = 0xffu;
            return E_OK;
        } else {
            /* Skip absent records when measuring or iterating a range. */
        }
        start += rows;
    }
#else
    const boolean supported = all;
    (void)size;
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    return ((data == NULL_PTR) && supported) ? E_OK : DEM_NO_SUCH_ELEMENT;
}

Std_ReturnType
Dem_GetSizeOfExtendedDataRecordSelection(uint8 ClientId,
                                         uint32 *SizeOfExtendedDataRecord)
{
    if (!Dem_Client(0x21u, ClientId)) {
        return E_NOT_OK;
    }
    if (SizeOfExtendedDataRecord == NULL_PTR) {
        Dem_Error(0x21u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.NextRecord == 0u) {
        Dem_Error(0x21u, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint32 total = 0u;
    const Std_ReturnType result = Dem_SelectedRecords(NULL_PTR, &total);
    if (result == E_OK) {
        *SizeOfExtendedDataRecord = total;
    }
    return result;
}

Std_ReturnType Dem_GetNextExtendedDataRecord(uint8 ClientId, uint8 *DestBuffer,
                                             uint16 *BufSize)
{
    if (!Dem_Client(0x20u, ClientId)) {
        return E_NOT_OK;
    }
    if ((DestBuffer == NULL_PTR) || (BufSize == NULL_PTR)) {
        Dem_Error(0x20u, DEM_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_Selected.NextRecord == 0u) {
        Dem_Error(0x20u, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint32 size = *BufSize;
    const Std_ReturnType result = Dem_SelectedRecords(DestBuffer, &size);
    if (result == E_OK) {
        *BufSize = (uint16)size;
    }
    return result;
}

static boolean Dem_Matches(uint32 dtc)
{
    return (Dem_Selected.Dtc == dtc) ||
           ((Dem_Selected.Dtc == (AOSAR_DEM_DTC_COUNT)) &&
            (Dem_MemoryOf(dtc) == Dem_Selected.Memory));
}

Std_ReturnType Dem_ClearDTC(uint8 ClientId)
{
    if (!Dem_Client(0x23u, ClientId)) {
        return E_NOT_OK;
    }
    const Std_ReturnType result = Dem_ClearSelection(0x23u);
    if (result != E_OK) {
        return result;
    }
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    if (Dem_Selected.Clear == DEM_CLEAR_REFUSED) {
        Dem_Selected.Clear = DEM_CLEAR_IDLE;
        return DEM_CLEAR_FAILED;
    }
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
    if (Dem_Selected.Clear == DEM_CLEAR_DONE) {
        Dem_Selected.Clear = DEM_CLEAR_IDLE;
        return E_OK;
    }
#ifdef DEM_HAS_HIDDEN_DTCS
    /* A completed clear can still be polled after visibility changes. */
    if ((Dem_Selected.Dtc < (AOSAR_DEM_DTC_COUNT)) &&
        Dem_DtcSuppressed(Dem_Selected.Dtc)) {
        return DEM_WRONG_DTC;
    }
#endif /* defined(DEM_HAS_HIDDEN_DTCS) */
    if ((Dem_Selected.Locked != (AOSAR_DEM_DTC_COUNT)) &&
        Dem_Matches(Dem_Selected.Locked)) {
        return DEM_BUSY;
    }
    Dem_Selected.NextRecord = 0u;
    Dem_Selected.NextFrame = 0u;
    Dem_Selected.Clear = DEM_CLEAR_REQUESTED;
    return DEM_PENDING;
}

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
boolean Dem_ClearDenied(uint32 dtc)
{
    return (Dem_Denied[dtc / 8u] & (1u << (dtc % 8u))) != 0u;
}

static boolean Dem_CheckPermissions(void)
{
    boolean denied = FALSE;
    for (uint32 i = 0u; i < sizeof(Dem_Denied); ++i) {
        Dem_Denied[i] = 0u;
    }
    /* SWS_Dem_00515, 01295. Ask each selected member once, even if
     * another member of the same DTC has already refused the clear. */
    for (uint32 i = 0u; i < (AOSAR_DEM_CLEAR_ALLOWED_COUNT); ++i) {
        const uint32 link = Aosar_DemClearAllowedIndices[i];
        const uint32 dtc = Aosar_DemEventDtcs[link].DtcIndex;
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
        if (!Dem_Available(Aosar_DemEventDtcs[link].EventIndex)) {
            continue;
        }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
        if (Dem_Matches(dtc)) {
            if (!Dem_ClearAllowed(i)) {
                Dem_Denied[dtc / 8u] |= (uint8)(1u << (dtc % 8u));
                denied = TRUE;
            }
        }
    }
    return denied;
}
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

static boolean Dem_ClearTarget(uint32 dtc)
{
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    if (Dem_AvailableMembers[dtc] == 0u) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    return Dem_Matches(dtc) && !Dem_ClearDenied(dtc);
#else
    return Dem_Matches(dtc);
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
}

static void Dem_ClearEventHistory(uint32 index)
{
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    if (!Dem_Available(index)) {
        return;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
#ifdef DEM_STATUS_NOTIFY
    const uint8 before = Dem_EventBits(index);
#endif /* defined(DEM_STATUS_NOTIFY) */
    Dem_HistoryType *state = &Dem_History[index];
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    Dem_ResetLamps(index);
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    /* A latched failsafe belongs to the external caller (Fig. 7.23). */
    state->Bits =
        (Dem_UdsStatusByteType)(DEM_INITIAL_UDS |
                                (state->Bits & DEM_UDS_STATUS_WIR));
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    state->Retired = FALSE;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    state->Previous = 0u;
#ifdef AOSAR_DEM_STORAGE_CONDITION_COUNT
    state->CountFailure = FALSE;
#endif /* defined(AOSAR_DEM_STORAGE_CONDITION_COUNT) */
#ifdef AOSAR_DEM_FDC_MAXIMA
    /* SWS_Dem_00794, 01203. Release both with the selected data. */
    state->CycleMax = 0u;
    state->ClearMax = 0u;
#endif /* defined(AOSAR_DEM_FDC_MAXIMA) */
    Dem_ResetMonitor(index, TRUE);
#ifdef DEM_STATUS_NOTIFY
    Dem_PublishChange(index, before);
#endif /* defined(DEM_STATUS_NOTIFY) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    Dem_RequestMonitorInit(index, DEM_INIT_MONITOR_CLEAR);
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
}

#ifdef AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
/* SWS_Dem_01249. The validated mappings follow the event table, so
 * a single pass finds every gap, including any trailing events. */
static void Dem_ClearUnmapped(void)
{
    uint32 link = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        if ((link < (AOSAR_DEM_EVENT_DTC_COUNT)) &&
            (Aosar_DemEventDtcs[link].EventIndex == i)) {
            ++link;
        } else {
            Dem_ClearEventHistory(i);
        }
    }
}
#endif /* defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) */

static Dem_ClearStateType Dem_ClearSelected(void)
{
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    const boolean denied = Dem_CheckPermissions();
    if (denied) {
        if (Dem_Selected.Dtc != (AOSAR_DEM_DTC_COUNT)) {
            return DEM_CLEAR_REFUSED;
        }
        /* SWS_Dem_01202. Each configured code has its single-DTC result,
         * including codes with no event, which have no veto. */
        uint32 i = 0u;
        while ((i < (AOSAR_DEM_DTC_COUNT)) && !Dem_ClearTarget(i)) {
            ++i;
        }
        if (i == (AOSAR_DEM_DTC_COUNT)) {
            return DEM_CLEAR_REFUSED;
        }
    }
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        if ((Dem_Prestored[i].Owner != 0u) &&
            Dem_ClearTarget(Dem_Prestored[i].Dtc)) {
            Dem_Prestored[i].Owner = 0u;
        }
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
    if (Dem_Selected.Dtc != (AOSAR_DEM_DTC_COUNT)) {
        Dem_FreeEntry(Dem_Selected.Dtc);
#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
    } else if (denied) {
        Dem_ClearPermittedEntries(Dem_Selected.Memory);
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */
    } else {
        Dem_ClearMemory(Dem_Selected.Memory);
#ifdef AOSAR_DEM_CLEAR_UNMAPPED_EVENTS
        /* ECUC_Dem_00941 references the primary memory only. */
        if (Dem_Selected.Memory == 0u) {
            Dem_ClearUnmapped();
        }
#endif /* defined(AOSAR_DEM_CLEAR_UNMAPPED_EVENTS) */
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (Dem_ClearTarget(link->DtcIndex)) {
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
            Dem_ReportWords(link->EventIndex, NULL_PTR);
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
            Dem_DropRecords(link->DtcIndex);
            Dem_FailedMembers[link->DtcIndex] = 0u;
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
            Dem_Trips[link->DtcIndex].Displaced = FALSE;
#endif /* Ordered entries with first storage */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
            const uint32 age = Dem_AgingIndex(link->DtcIndex);
            if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
                Dem_Aging[age] = (Dem_AgingType){ 0u };
            }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
            Dem_ClearEventHistory(link->EventIndex);
        }
    }
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        if (Dem_ClearTarget(Aosar_DemImmediateDtcs[i])) {
            Dem_Occurred[i] = FALSE;
        }
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
    return DEM_CLEAR_DONE;
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_NATIVE_DEM_DTC
/* SWS_Dem_00163. A member failure while another member remains
 * continuously failed is not a new failure of the combined DTC. */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
static void Dem_DiscardPrestore(uint32 dtc, uint8 triggers)
{
    /* SWS_Dem_00969. A failed allocation also consumes the sample.
     * An unrelated status transition need not trigger any record. */
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        Dem_PrestoreType *sample = &Dem_Prestored[i];
        if ((sample->Owner != 0u) && (sample->Dtc == dtc)) {
            const uint8 match =
                Dem_Pending[sample->Owner - 1u].Triggers & triggers;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
            if (Dem_ConfiguredFrames(dtc) && !Dem_FrameRequested(dtc, match)) {
                continue;
            }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            if (match != 0u) {
                sample->Owner = 0u;
            }
        }
    }
}
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

static void Dem_Admit(uint32 dtc, uint8 api)
{
    const Dem_TripType *trip = &Dem_Trips[dtc];
    const Aosar_DemStorageTriggerType trigger =
        Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger;
    const boolean failed = (trip->Flags & DEM_TRIP_RISE) != 0u;
    const boolean confirmed = (trip->After & DEM_UDS_STATUS_CDTC) != 0u;
    const boolean pending = ((trip->After & DEM_UDS_STATUS_PDTC) != 0u) &&
                            ((trip->Before & DEM_UDS_STATUS_PDTC) == 0u);
    const boolean preliminary = (trip->Flags & DEM_TRIP_FDC) != 0u;
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    /* SWS_Dem_00772. A qualified failure can leave combined TF high. */
    if ((trip->Flags & DEM_TRIP_FAIL) != 0u) {
        Dem_CycleCountsType *counts = Dem_CycleCounts(dtc);
        if (counts != NULL_PTR) {
            counts->SinceLast = 0u;
#ifdef AOSAR_DEM_TESTED_CYCLES
            counts->TestedLast = 0u;
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
        }
    }
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
    uint8 triggers = failed ? DEM_UDS_STATUS_TF : 0u;
    boolean requested =
        (confirmed &&
         (failed || ((trip->Before & DEM_UDS_STATUS_CDTC) == 0u))) ||
        ((trigger != AOSAR_DEM_TRIGGER_ON_CONFIRMED) &&
         (failed || pending || preliminary));
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    /* SWS_Dem_00798. A record trigger can retry a rejected allocation. */
    const boolean configured = Dem_ConfiguredFrames(dtc);
    if (configured) {
        triggers = Dem_FrameTriggers(dtc);
        requested = requested || Dem_FrameRequested(dtc, triggers);
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    /* SWS_Dem_00810. Do not pass extended triggers to the frame sampler. */
    const boolean resident = Dem_Stored(dtc);
    const uint8 external = Dem_ExternalTriggers(dtc);
    requested = requested || Dem_ExternalRequested(dtc, external);
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
    if (Dem_RecordLocked(dtc)) {
        /* Keep status, chronology and occurrence live. A record-only
         * FDC crossing cannot justify a new slot without a sample. */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
        Dem_DiscardPrestore(dtc, triggers);
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
        if (requested && (failed || pending || confirmed ||
                          (trigger == AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD))) {
            Dem_StoreEntry(dtc, failed ? DEM_UDS_STATUS_TF : 0u, api);
        }
        return;
    }
    if (requested) {
        Dem_StoreEntry(dtc, triggers, api);
    }
#ifdef AOSAR_DEM_EXTERNAL_RECORD_COUNT
    if (resident || Dem_Stored(dtc)) {
        Dem_CaptureExternal(dtc, external, resident, api);
    }
#endif /* defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT) */
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    /* Only the first sample of each trigger enters an immediate write.
     * Readers observe task-time inputs, not intermediate monitor data. */
    if (configured && ((trip->Rises > 1u) || (trip->Failures > 1u)) &&
        Dem_Stored(dtc)) {
        for (uint32 i = 1u; (i < trip->Rises) || (i < trip->Failures); ++i) {
            uint8 repeat = (i < trip->Rises) ? DEM_UDS_STATUS_TF : 0u;
            if (i < trip->Failures) {
                repeat |= DEM_FRAME_EVERY;
            }
            Dem_SampleRecords(dtc, repeat, i + 1u, api);
        }
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    Dem_DiscardPrestore(dtc, triggers);
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
}

#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
boolean Dem_WasDisplaced(uint32 dtc)
{
    return Dem_Trips[dtc].Displaced;
}

void Dem_FirstEntry(uint32 dtc, uint32 victim, uint8 api)
{
    const uint32 first = Dem_FirstIndex(dtc);
    if (first < (AOSAR_DEM_DTC_IMMEDIATE_COUNT)) {
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
        /* Admission succeeded. Capture one sample per rising trigger
         * before aging consumes the trip and before publishing the key. */
        const uint8 triggers =
            Dem_RecordLocked(dtc) ? 0u : Dem_ExternalTriggers(dtc);
        const uint32 end = Dem_ExternalStart(dtc + 1u);
        for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
            if ((Aosar_DemExternalRecords[i].Trigger & triggers) != 0u) {
                Dem_SampleExternal(i, api);
            }
        }
#else
        (void)api;
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
        const uint32 age = Dem_AgingIndex(dtc);
        if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
            /* Consume the aging update here, before encoding this row. */
            Dem_ObserveAging(age);
            Dem_Trips[dtc].Flags = 0u;
        }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
        Dem_StoreFirst(first, victim);
    }
}
#endif /* Ordered entries with first storage */

static void Dem_Triggers(uint8 api)
{
    if (Dem_FirstTrip != 0u) {
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            Dem_Trips[link->DtcIndex].After |=
                Dem_History[link->EventIndex].Bits;
        }
        while (Dem_FirstTrip != 0u) {
            const uint32 dtc = Dem_FirstTrip - 1u;
            if (Dem_Trips[dtc].Flags != 0u) {
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
                Dem_DataUpdated = FALSE;
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
                Dem_Admit(dtc, api);
#ifdef AOSAR_DEM_DATA_CHANGE_COUNT
                /* SWS_Dem_00995. All readers have returned. Notify before
                 * the next admission could displace this entry. */
                if (Dem_DataUpdated) {
                    Dem_NotifyData(dtc);
                }
#endif /* defined(AOSAR_DEM_DATA_CHANGE_COUNT) */
            }
            Dem_FirstTrip = Dem_Trips[dtc].Next;
        }
        Dem_LastTrip = 0u;
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        if (Dem_Trips[Aosar_DemAgingDtcs[i].DtcIndex].Flags != 0u) {
            Dem_ObserveAging(i);
        }
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        const uint32 dtc = Aosar_DemImmediateDtcs[i];
        if (!Dem_Occurred[i] && (Dem_Trips[dtc].Flags != 0u) &&
            Dem_Stored(dtc)) {
            Dem_Occurred[i] = TRUE;
            Dem_StoreFirst(i, AOSAR_DEM_DTC_COUNT);
        }
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        Dem_TripType *trip = &Dem_Trips[Aosar_DemEventDtcs[i].DtcIndex];
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
        /* A later admission may still have to reclaim this saved key. */
        *trip = (Dem_TripType){ .Displaced = trip->Displaced };
#else
        *trip = (Dem_TripType){ 0u };
#endif /* Ordered entries with first storage */
    }
}
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_DEM_EVENT_AVAILABILITY
/* SWS_Dem_01109. Use the full event byte, including automatic WIR.
 * All members of a combined DTC share its entry. */
static boolean Dem_CanDisable(uint32 event)
{
    const uint8 blocked = DEM_UDS_STATUS_TF | DEM_UDS_STATUS_PDTC |
                          DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_WIR;
    if (((Dem_EventBits(event) & blocked) != 0u) ||
        Dem_Pending[event].Failed || (Dem_Pending[event].Indicator == 2u)) {
        return FALSE;
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    const uint32 dtc = Dem_EventDtc(event);
    if ((dtc < (AOSAR_DEM_DTC_COUNT)) && Dem_Stored(dtc)) {
        return FALSE;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    return TRUE;
}

Std_ReturnType Dem_SetEventAvailable(Dem_EventIdType EventId,
                                     boolean AvailableStatus)
{
    if (!Dem_Ready(0x37u, TRUE)) {
        return E_NOT_OK;
    }
    const uint32 event = Dem_FindEvent(EventId);
    if (event == (AOSAR_DEM_EVENT_COUNT)) {
        /* SWS_Dem_01345. Variant exclusions have no runtime state. */
        if (!Dem_UnavailableEvent(EventId)) {
            Dem_Error(0x37u, DEM_E_PARAM_DATA);
        }
        return E_NOT_OK;
    }
    const boolean change = Dem_Available(event) != AvailableStatus;
    if (!AvailableStatus && !Dem_CanDisable(event)) {
        return E_NOT_OK;
    }
    Dem_Pending[event].Toggle = change;
    return E_OK;
}

#if defined(AOSAR_DEM_DTC_AGING_COUNT) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
/* An expired entry has no slot to protect it. Keep its final age only
 * while the remaining history can still justify it on the next boot. */
static void Dem_CheckRemovedAge(uint32 dtc)
{
    const uint32 age = Dem_AgingIndex(dtc);
    if (age == (AOSAR_DEM_DTC_AGING_COUNT)) {
        return;
    }
    const boolean removed = Dem_Aging[age].Phase == DEM_AGE_REMOVED;
    const boolean needFailure =
        !Dem_FdcSource(dtc) && !AOSAR_DEM_AGING_CLEAR_TFSLC;
    boolean retired = FALSE;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if ((link->DtcIndex == dtc) && Dem_Available(link->EventIndex)) {
            const Dem_HistoryType *member = &Dem_History[link->EventIndex];
            if (member->Retired) {
                retired = TRUE;
            } else if (((member->Bits & DEM_UDS_STATUS_TFSLC) != 0u) ||
                       (removed && !needFailure &&
                        ((member->Bits & DEM_UDS_STATUS_TNCSLC) == 0u))) {
                return;
            }
        }
    }
    if (retired) {
        /* A later unconfirmed failure reset the age without admission.
         * Its removal leaves only the earlier aged pending occurrence. */
        Dem_Aging[age].Phase = DEM_AGE_REMOVED;
        Dem_Aging[age].Count = Aosar_DemAgingDtcs[age].Threshold;
    } else if (removed) {
        Dem_Aging[age] = (Dem_AgingType){ 0u };
    } else {
        /* No aging history remains. */
    }
}
#endif /* Aging with ordered storage */

/* SWS_Dem_01302, 01110, 01111. Reports and admission can protect an
 * event between request and commit. Never erase a newly arrived fault. */
static void Dem_ApplyAvailability(uint32 event)
{
    const boolean disable = Dem_Available(event);
    if (disable && !Dem_CanDisable(event)) {
        return;
    }
#ifdef DEM_STATUS_NOTIFY
    const uint8 before = Dem_EventBits(event);
#endif /* defined(DEM_STATUS_NOTIFY) */
    const uint8 threshold = Dem_History[event].Threshold;
    Dem_History[event] = (Dem_HistoryType){
        .Bits = disable ? 0u : DEM_INITIAL_UDS,
        .Threshold = threshold,
        .Unavailable = disable
    };
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    Dem_ResetLamps(event);
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
    const uint32 dtc = Dem_EventDtc(event);
    if (dtc < (AOSAR_DEM_DTC_COUNT)) {
        if (disable) {
            --Dem_AvailableMembers[dtc];
#if defined(AOSAR_DEM_DTC_AGING_COUNT) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
            Dem_CheckRemovedAge(dtc);
#endif /* Aging with ordered storage */
        } else {
            ++Dem_AvailableMembers[dtc];
        }
    }
#ifdef AOSAR_DEM_MONITOR_DATA_COUNT
    const uint32 word = Dem_WordSlot(dtc);
    if ((word < (AOSAR_DEM_MONITOR_DATA_COUNT)) &&
        (Dem_WordOwner[word] == (event + 1u))) {
        Dem_ReportWords(event, NULL_PTR);
    }
#endif /* defined(AOSAR_DEM_MONITOR_DATA_COUNT) */
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    const uint32 slot = Dem_PrestoreSlot(event + 1u);
    if (slot < (AOSAR_DEM_PRESTORE_SLOTS)) {
        Dem_Prestored[slot].Owner = 0u;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    Dem_ResetMonitor(event, TRUE);
#ifdef DEM_STATUS_NOTIFY
    Dem_PublishChange(event, before);
#endif /* defined(DEM_STATUS_NOTIFY) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    if (!disable) {
        Dem_RequestMonitorInit(event, DEM_INIT_MONITOR_REENABLED);
    }
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
}
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */

void Dem_ProcessStatus(uint8 api)
{
#ifdef AOSAR_NATIVE_DEM_DTC
    if (Dem_FirstTrip != 0u) {
        for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
            const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
            const uint32 index = link->EventIndex;
            Dem_Trips[link->DtcIndex].Before |= Dem_History[index].Bits;
        }
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_Apply(i);
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_Triggers(api);
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_SLOTS); ++i) {
        if (Dem_Prestored[i].Expired) {
            Dem_Prestored[i].Owner = 0u;
        }
    }
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */
#else
    (void)api;
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
        if (Dem_Pending[i].Toggle) {
            Dem_ApplyAvailability(i);
        }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
        Dem_Pending[i] = (Dem_UpdateType){ 0 };
    }
    if (Dem_Restart != (AOSAR_DEM_CYCLE_COUNT)) {
        Dem_RestartCycles();
    }
#ifdef AOSAR_NATIVE_DEM_DTC
    Dem_ClearStateType completion = DEM_CLEAR_IDLE;
    if (Dem_Selected.Clear == DEM_CLEAR_REQUESTED) {
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
        /* SWS_Dem_01240. One request can cover many events. */
        Dem_NotifyClear(TRUE, Dem_Selected.Dtc, Dem_Selected.Memory);
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */
        completion = Dem_ClearSelected();
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#ifdef AOSAR_DEM_INIT_MONITOR_COUNT
    Dem_DispatchMonitorInit();
#endif /* defined(AOSAR_DEM_INIT_MONITOR_COUNT) */
#ifdef AOSAR_NATIVE_DEM_DTC
    /* SWS_Dem_00573. A clear remains pending throughout notification. */
    if (completion != DEM_CLEAR_IDLE) {
#ifdef AOSAR_DEM_CLEAR_NOTIFY_COUNT
        /* SWS_Dem_01241, 00570. Completion refers to volatile memory. */
        Dem_NotifyClear(FALSE, Dem_Selected.Dtc, Dem_Selected.Memory);
#endif /* defined(AOSAR_DEM_CLEAR_NOTIFY_COUNT) */
        Dem_Selected.Clear = completion;
    }
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

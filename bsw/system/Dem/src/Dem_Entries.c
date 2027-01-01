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
 * @file Dem_Entries.c
 * @brief Memory-local admission, eviction and overflow for mapped UDS codes.
 */

#include "Dem_Status.h"
#include "Aosar_DemDtc_Cfg.h"
#include "Dem.h"
#include "Dem_Dcm.h"
#include "Dem_StatusConfig.h"
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

typedef struct
{
    uint16 Next;          /**< DTC table index, count at end. */
    uint8 Memory;         /**< Memory index, count without a valid filter. */
    uint8 Mask;           /**< Requested UDS status bits. */
    uint8 Rank;           /**< Entries already visited, newest first. */
    boolean Recent;       /**< Pending or confirmed bits only. */
    boolean WithSeverity; /**< Restrict by the configured severity. */
    boolean WithFdc;      /**< Restrict to positive, unqualified FDCs. */
    uint8 Severity;       /**< Requested severity bits. */
    uint8 Record;         /**< Exact record, zero for Dem_SetDTCFilter. */
} Dem_DtcFilterType;

/* One-based ranks within the primary memory. Zero excludes a slot
 * until the corresponding history bit is set. */
typedef struct
{
    uint8 Failed;
    uint8 Confirmed;
} Dem_RankType;

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

static Dem_DtcFilterType Dem_Filter;
static Dem_RankType Dem_Ranks[DEM_ENTRY_LIMIT];
static Dem_RankType Dem_Totals;

/* Owned by Dem. Serialize reads with admission and clear. PreInit
 * and shutdown drop every occupied prefix before any restoration. */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
Dem_MemoryStateType Dem_Memories[AOSAR_DEM_DTC_MEMORY_COUNT];
#else
static Dem_MemoryStateType Dem_Memories[AOSAR_DEM_DTC_MEMORY_COUNT];
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

void Dem_ClearMemory(uint32 memory)
{
    Dem_Memories[memory].Count = 0u;
    Dem_Memories[memory].Overflow = FALSE;
    if (memory == 0u) {
        Dem_Totals = (Dem_RankType){ 0u };
    }
}

/* Return the length of the occupied prefix for a nonresident DTC. */
static uint32 Dem_Position(const Dem_MemoryStateType *state, uint32 dtc)
{
    uint32 i = 0u;
    while ((i < state->Count) && (state->Codes[i] != dtc)) {
        ++i;
    }
    return i;
}

boolean Dem_Stored(uint32 dtc)
{
    const Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    return Dem_Position(state, dtc) < state->Count;
}

#ifdef AOSAR_DEM_CYCLE_COUNTERS
Dem_CycleCountsType *Dem_CycleCounts(uint32 dtc)
{
    Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    const uint32 pos = Dem_Position(state, dtc);
    return (pos < state->Count) ? &state->Cycles[pos] : NULL_PTR;
}
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */

#ifdef AOSAR_DEM_OCCURRENCE
uint8 Dem_Occurrence(uint32 dtc)
{
    const Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    const uint32 pos = Dem_Position(state, dtc);
    return (pos < state->Count) ? state->Occurrences[pos] : 0u;
}
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

/* Each rank is assigned once per resident. Even at capacity a new
 * rank has at most 254 predecessors. Requalification only moves the slot. */
static void Dem_ObserveOrder(uint32 pos)
{
    const uint8 bits = Dem_EntryStatus(Dem_Memories[0].Codes[pos]);
    Dem_RankType *rank = &Dem_Ranks[pos];
    if ((rank->Failed == 0u) && ((bits & DEM_UDS_STATUS_TFSLC) != 0u)) {
        ++Dem_Totals.Failed;
        rank->Failed = Dem_Totals.Failed;
    }
    if ((rank->Confirmed == 0u) && ((bits & DEM_UDS_STATUS_CDTC) != 0u)) {
        ++Dem_Totals.Confirmed;
        rank->Confirmed = Dem_Totals.Confirmed;
    }
}

#ifdef AOSAR_NATIVE_DEM_NVM
void Dem_RestoreOrder(void)
{
    /* Existing blocks carry no independent first-failure or confirmation
     * timestamps. Seed both from the recovered oldest-to-newest prefix. */
    Dem_Totals = (Dem_RankType){ 0u };
    for (uint32 i = 0u; i < Dem_Memories[0].Count; ++i) {
        Dem_Ranks[i] = (Dem_RankType){ 0u };
        Dem_ObserveOrder(i);
    }
}
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

static void Dem_ForgetOrder(uint32 pos)
{
    const Dem_RankType removed = Dem_Ranks[pos];
    for (uint32 i = 0u; i < Dem_Memories[0].Count; ++i) {
        if ((removed.Failed != 0u) && (Dem_Ranks[i].Failed > removed.Failed)) {
            --Dem_Ranks[i].Failed;
        }
        if ((removed.Confirmed != 0u) &&
            (Dem_Ranks[i].Confirmed > removed.Confirmed)) {
            --Dem_Ranks[i].Confirmed;
        }
    }
    if (removed.Failed != 0u) {
        --Dem_Totals.Failed;
    }
    if (removed.Confirmed != 0u) {
        --Dem_Totals.Confirmed;
    }
}

static void Dem_Remove(Dem_MemoryStateType *state, uint32 pos, boolean moving)
{
    if (pos < state->Count) {
        const boolean primary = state == &Dem_Memories[0];
        if (primary && !moving) {
            Dem_ForgetOrder(pos);
        }
        --state->Count;
        for (uint32 i = pos; i < state->Count; ++i) {
            state->Codes[i] = state->Codes[i + 1u];
            if (primary) {
                Dem_Ranks[i] = Dem_Ranks[i + 1u];
            }
#ifdef AOSAR_DEM_CYCLE_COUNTERS
            state->Cycles[i] = state->Cycles[i + 1u];
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
            state->Occurrences[i] = state->Occurrences[i + 1u];
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        }
    }
}

void Dem_FreeEntry(uint32 dtc)
{
    Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    Dem_Remove(state, Dem_Position(state, dtc), FALSE);
}

#ifdef AOSAR_DEM_CLEAR_ALLOWED_COUNT
void Dem_ClearPermittedEntries(uint32 memory)
{
    /* SWS_Dem_00399. Keep overflow on a partial group clear. Remove
     * backwards so that a shifted survivor is never visited twice. */
    Dem_MemoryStateType *state = &Dem_Memories[memory];
    for (uint32 i = state->Count; i > 0u; --i) {
        if (!Dem_ClearDenied(state->Codes[i - 1u])) {
            Dem_Remove(state, i - 1u, FALSE);
        }
    }
}
#endif /* defined(AOSAR_DEM_CLEAR_ALLOWED_COUNT) */

/* SWS_Dem_00406, SWS_Dem_00692, SWS_Dem_00693. Equal priority requires
 * an untested resident. Keep the first candidate on every remaining tie. */
static uint32 Dem_Victim(const Dem_MemoryStateType *state,
                         Aosar_DemDisplacementType strategy, uint32 dtc)
{
    uint32 victim = state->Count;
    if (strategy != AOSAR_DEM_DISPLACEMENT_NONE) {
        const uint8 priority = Dem_Priority(dtc);
        uint8 worst = priority;
        boolean active = FALSE;
        for (uint32 i = 0u; i < state->Count; ++i) {
            const uint32 code = state->Codes[i];
            const uint8 rank = Dem_Priority(code);
            if ((rank < worst) || Dem_RecordLocked(code)) {
                continue;
            }
            const uint8 bits = Dem_EntryStatus(code);
            if ((rank == priority) && ((bits & DEM_UDS_STATUS_TNCTOC) == 0u)) {
                continue;
            }
            const boolean failed = (bits & DEM_UDS_STATUS_TF) != 0u;
            if ((victim == state->Count) || (rank > worst) ||
                ((strategy == AOSAR_DEM_DISPLACEMENT_FULL) && active &&
                 !failed)) {
                worst = rank;
                active = failed;
                victim = i;
            }
        }
    }
    return victim;
}

void Dem_StoreEntry(uint32 dtc, uint8 triggers, uint8 api)
{
    const uint32 memory = Dem_MemoryOf(dtc);
    const Aosar_DemMemoryType *cfg = &Aosar_DemMemories[memory];
    Dem_MemoryStateType *state = &Dem_Memories[memory];
    uint32 pos = Dem_Position(state, dtc);
    const boolean present = pos < state->Count;
    uint32 victim = AOSAR_DEM_DTC_COUNT;
    Dem_RankType rank = { 0u };
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    /* SWS_Dem_01358. Moving a resident is not a new admission. */
    Dem_CycleCountsType cycles = { 0u };
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
    /* SWS_Dem_00523. Every admission starts a fresh entry. */
    uint8 occurrences = 1u;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    if (present) {
        if (memory == 0u) {
            Dem_ObserveOrder(pos);
            rank = Dem_Ranks[pos];
        }
        if ((triggers & DEM_UDS_STATUS_TF) == 0u) {
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
            /* Confirmation or a new cycle need not refresh the TF order. */
            if (triggers != 0u) {
                Dem_Capture(dtc, api);
            }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
            return;
        }
#ifdef AOSAR_DEM_OCCURRENCE
        /* SWS_Dem_00625. Widen before adding the deferred edges. */
        const uint32 sum =
            (uint32)state->Occurrences[pos] + Dem_OccurrenceRises(dtc);
        occurrences = (sum < 255u) ? (uint8)sum : 255u;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
#ifdef AOSAR_DEM_CYCLE_COUNTERS
        cycles = state->Cycles[pos];
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
        Dem_Remove(state, pos, TRUE);
    } else if (state->Count >= cfg->Capacity) {
        state->Overflow = TRUE;
        pos = Dem_Victim(state, cfg->Displacement, dtc);
        if (pos == state->Count) {
            return;
        }
        victim = state->Codes[pos];
        Dem_Displace(victim);
        Dem_Remove(state, pos, FALSE);
    } else {
        /* A new code fits without replacement. */
    }
    /* Every caller supplies a mapped DTC. Even when Capacity exceeds
     * DEM_ENTRY_LIMIT a new distinct mapping has room in the prefix. */
    state->Codes[state->Count] = (uint16)dtc;
    if (memory == 0u) {
        Dem_Ranks[state->Count] = rank;
        if (!present) {
            Dem_ObserveOrder(state->Count);
        }
    }
#ifdef AOSAR_DEM_CYCLE_COUNTERS
    state->Cycles[state->Count] = cycles;
#endif /* defined(AOSAR_DEM_CYCLE_COUNTERS) */
#ifdef AOSAR_DEM_OCCURRENCE
    state->Occurrences[state->Count] = occurrences;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    ++state->Count;
#ifdef AOSAR_DEM_FREEZE_ELEMENT_COUNT
    if (triggers != 0u) {
        Dem_Capture(dtc, api);
    }
#else
    (void)api;
#endif /* defined(AOSAR_DEM_FREEZE_ELEMENT_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    if (!present) {
        Dem_FirstEntry(dtc, victim, api);
    }
#endif /* Ordered entries with first storage */
}

boolean Dem_Client(uint8 api, uint8 client)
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

uint32 Dem_Memory(Dem_DTCOriginType origin)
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

void Dem_ResetDtcFilter(void)
{
    Dem_Filter.Memory = AOSAR_DEM_DTC_MEMORY_COUNT;
}

/* SWS_Dem_00057, 00649, 01058. Keep the original mask: zero requests
 * every supported code, but a nonzero unsupported mask matches none. */
Std_ReturnType Dem_SetDTCFilter(uint8 ClientId, uint8 DTCStatusMask,
                                Dem_DTCFormatType DTCFormat,
                                Dem_DTCOriginType DTCOrigin,
                                boolean FilterWithSeverity,
                                Dem_DTCSeverityType DTCSeverityMask,
                                boolean FilterForFaultDetectionCounter)
{
    if (!Dem_Client(0x13u, ClientId)) {
        return E_NOT_OK;
    }
    Dem_ResetDtcFilter();
    const uint32 memory = Dem_Memory(DTCOrigin);
    if ((DTCFormat != DEM_DTC_FORMAT_UDS) ||
        (memory == (AOSAR_DEM_DTC_MEMORY_COUNT))) {
        Dem_Error(0x13u, DEM_E_WRONG_CONFIGURATION);
        return E_NOT_OK;
    }
    const uint8 bits = DTCStatusMask & Aosar_DemMemories[memory].StatusMask;
    const uint8 history = DEM_UDS_STATUS_PDTC | DEM_UDS_STATUS_CDTC;
    Dem_Filter = (Dem_DtcFilterType){ .Memory = (uint8)memory,
                                      .Mask = DTCStatusMask,
                                      .WithSeverity = FilterWithSeverity,
                                      .Severity = DTCSeverityMask,
                                      .WithFdc = FilterForFaultDetectionCounter,
                                      .Recent = (bits != 0u) &&
                                                ((bits & history) == bits) };
    return E_OK;
}

/* SWS_Dem_01362, 01378. Support depends on configuration, even before
 * the first event report or after an entry has left primary memory. */
Std_ReturnType Dem_SetDTCFilterByExtendedDataRecordNumber(
    uint8 ClientId, Dem_DTCFormatType DTCFormat,
    uint8 ExtendedDataRecordNumber)
{
    if (!Dem_Client(0xc1u, ClientId)) {
        return E_NOT_OK;
    }
    Dem_ResetDtcFilter();
    if (DTCFormat != DEM_DTC_FORMAT_UDS) {
        Dem_Error(0xc1u, DEM_E_WRONG_CONFIGURATION);
        return E_NOT_OK;
    }
    if ((ExtendedDataRecordNumber == 0u) ||
        (ExtendedDataRecordNumber > 0xfdu)) {
        return E_NOT_OK;
    }
    Dem_Filter = (Dem_DtcFilterType){ .Memory = 0u,
                                      .Record = ExtendedDataRecordNumber };
    return E_OK;
}

static boolean Dem_ReadReady(uint8 api, uint8 client, boolean provided)
{
    if (!Dem_Client(api, client)) {
        return FALSE;
    }
    if (!provided) {
        Dem_Error(api, DEM_E_PARAM_POINTER);
        return FALSE;
    }
    return TRUE;
}

static boolean Dem_FilterReady(uint8 api, uint8 client, boolean provided)
{
    if (!Dem_ReadReady(api, client, provided)) {
        return FALSE;
    }
    if (Dem_Filter.Memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        Dem_Error(api, DEM_E_WRONG_CONDITION);
        return FALSE;
    }
    return TRUE;
}

static boolean Dem_FilterMatch(uint32 dtc, uint8 *status, sint8 *fdc)
{
#ifdef AOSAR_DEM_DTC_SUPPRESSION
    if (Dem_DtcSuppressed(dtc)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
    if (Dem_MemoryOf(dtc) != Dem_Filter.Memory) {
        return FALSE;
    }
    if (Dem_Filter.Record != 0u) {
#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
        if (Dem_ExactRecord(dtc, Dem_Filter.Record) ==
            (AOSAR_DEM_EXTENDED_ELEMENT_COUNT)) {
            return FALSE;
        }
#else
        return FALSE;
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */
    }
    if (Dem_Filter.WithSeverity &&
        ((Dem_Severity(dtc) & Dem_Filter.Severity) == 0u)) {
        return FALSE;
    }
    if (!Dem_DtcStatus(dtc, status) ||
        ((Dem_Filter.Mask != 0u) && ((*status & Dem_Filter.Mask) == 0u))) {
        return FALSE;
    }
    if (Dem_Filter.WithFdc) {
        /* SWS_Dem_00513. An unavailable member cannot add a positive hit. */
        const Dem_DtcFdcType sample = Dem_DtcFdc(dtc);
        if (!sample.Valid || (sample.Current <= 0) || (sample.Current == 127)) {
            return FALSE;
        }
        if (fdc != NULL_PTR) {
            *fdc = sample.Current;
        }
    }
    return TRUE;
}

Std_ReturnType Dem_GetNumberOfFilteredDTC(uint8 ClientId,
                                          uint16 *NumberOfFilteredDTC)
{
    if (!Dem_FilterReady(0x17u, ClientId, NumberOfFilteredDTC != NULL_PTR)) {
        return E_NOT_OK;
    }
    uint16 count = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        uint8 status;
        if (Dem_FilterMatch(i, &status, NULL_PTR)) {
            ++count;
        }
    }
    *NumberOfFilteredDTC = count;
    return E_OK;
}

/* SWS_Dem_00410, 00411. This profile resets CDTC on displacement.
 * For pending/confirmed queries visit the occupied prefix newest first,
 * then include matching codes without a slot (e.g. admission refused). */
static uint32 Dem_FilterNext(uint8 *status, sint8 *fdc)
{
    if (Dem_Filter.Recent) {
        const Dem_MemoryStateType *state = &Dem_Memories[Dem_Filter.Memory];
        while (Dem_Filter.Rank < state->Count) {
            ++Dem_Filter.Rank;
            const uint32 dtc =
                state->Codes[(uint32)state->Count - Dem_Filter.Rank];
            if (Dem_FilterMatch(dtc, status, fdc)) {
                return dtc;
            }
        }
        Dem_Filter.Rank = DEM_ENTRY_LIMIT;
    }
    while (Dem_Filter.Next < (AOSAR_DEM_DTC_COUNT)) {
        const uint32 dtc = Dem_Filter.Next;
        ++Dem_Filter.Next;
        if (Dem_Filter.Recent && Dem_Stored(dtc)) {
            continue;
        }
        if (Dem_FilterMatch(dtc, status, fdc)) {
            return dtc;
        }
    }
    return AOSAR_DEM_DTC_COUNT;
}

Std_ReturnType Dem_GetNextFilteredDTC(uint8 ClientId, uint32 *DTC,
                                      uint8 *DTCStatus)
{
    if (!Dem_FilterReady(0x18u, ClientId,
                         (DTC != NULL_PTR) && (DTCStatus != NULL_PTR))) {
        return E_NOT_OK;
    }
    uint8 status = 0u;
    const uint32 dtc = Dem_FilterNext(&status, NULL_PTR);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return DEM_NO_SUCH_ELEMENT;
    }
    *DTC = Aosar_DemDtcs[dtc].Value;
    *DTCStatus = status;
    return E_OK;
}

Std_ReturnType Dem_GetNextFilteredDTCAndFDC(uint8 ClientId, uint32 *DTC,
                                            sint8 *DTCFaultDetectionCounter)
{
    const boolean provided =
        (DTC != NULL_PTR) && (DTCFaultDetectionCounter != NULL_PTR);
    if (!Dem_FilterReady(0x3bu, ClientId, provided)) {
        return E_NOT_OK;
    }
    if (!Dem_Filter.WithFdc) {
        Dem_Error(0x3bu, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint8 status;
    const uint32 dtc = Dem_FilterNext(&status, DTCFaultDetectionCounter);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return DEM_NO_SUCH_ELEMENT;
    }
    *DTC = Aosar_DemDtcs[dtc].Value;
    return E_OK;
}

Std_ReturnType
Dem_GetNextFilteredDTCAndSeverity(uint8 ClientId, uint32 *DTC, uint8 *DTCStatus,
                                  Dem_DTCSeverityType *DTCSeverity,
                                  uint8 *DTCFunctionalUnit)
{
    const boolean provided = (DTC != NULL_PTR) && (DTCStatus != NULL_PTR) &&
                             (DTCSeverity != NULL_PTR) &&
                             (DTCFunctionalUnit != NULL_PTR);
    if (!Dem_FilterReady(0x3du, ClientId, provided)) {
        return E_NOT_OK;
    }
    if (Dem_Filter.Record != 0u) {
        Dem_Error(0x3du, DEM_E_WRONG_CONDITION);
        return E_NOT_OK;
    }
    uint8 status = 0u;
    const uint32 dtc = Dem_FilterNext(&status, NULL_PTR);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return DEM_NO_SUCH_ELEMENT;
    }
    *DTC = Aosar_DemDtcs[dtc].Value;
    *DTCStatus = status;
    *DTCSeverity = Dem_Severity(dtc);
    *DTCFunctionalUnit = Dem_FunctionalUnit(dtc);
    return E_OK;
}

static uint32 Dem_ReadOrigin(uint8 api, uint8 client, Dem_DTCOriginType origin,
                             boolean provided)
{
    if (!Dem_ReadReady(api, client, provided)) {
        return AOSAR_DEM_DTC_MEMORY_COUNT;
    }
    const uint32 memory = Dem_Memory(origin);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        Dem_Error(api, DEM_E_PARAM_DATA);
    }
    return memory;
}

Std_ReturnType Dem_GetDTCByOccurrenceTime(uint8 ClientId,
                                         Dem_DTCRequestType DTCRequest,
                                         uint32 *DTC)
{
    if (!Dem_ReadReady(0x19u, ClientId, DTC != NULL_PTR)) {
        return E_NOT_OK;
    }
    if ((DTCRequest < DEM_FIRST_FAILED_DTC) ||
        (DTCRequest > DEM_MOST_REC_DET_CONFIRMED_DTC)) {
        Dem_Error(0x19u, DEM_E_PARAM_DATA);
        return E_NOT_OK;
    }
    const Dem_MemoryStateType *primary = &Dem_Memories[0];
    uint32 match = primary->Count;
    const boolean first = (DTCRequest == DEM_FIRST_FAILED_DTC) ||
                          (DTCRequest == DEM_FIRST_DET_CONFIRMED_DTC);
    const boolean confirmed = (DTCRequest == DEM_FIRST_DET_CONFIRMED_DTC) ||
                              (DTCRequest == DEM_MOST_REC_DET_CONFIRMED_DTC);
    uint8 best = 0u;
    /* Choose among visible ranks without renumbering hidden residents.
     * Latest failure follows slot order, independent of the first rank. */
    for (uint32 i = 0u; i < primary->Count; ++i) {
#ifdef AOSAR_DEM_DTC_SUPPRESSION
        if (Dem_DtcSuppressed(primary->Codes[i])) {
            continue;
        }
#endif /* defined(AOSAR_DEM_DTC_SUPPRESSION) */
        const uint8 rank = confirmed ? Dem_Ranks[i].Confirmed : Dem_Ranks[i].Failed;
        if ((rank != 0u) && ((best == 0u) ||
            (first ? (rank < best) : (!confirmed || (rank > best))))) {
            match = i;
            best = rank;
        }
    }
    if (match == primary->Count) {
        return DEM_NO_SUCH_ELEMENT;
    }
    *DTC = Aosar_DemDtcs[primary->Codes[match]].Value;
    return E_OK;
}

Dem_DTCTranslationFormatType Dem_GetTranslationType(uint8 ClientId)
{
    if (!Dem_Client(0x3cu, ClientId)) {
        /* The service has no error result. Keep all valid formats distinct. */
        return 0xffu;
    }
    return AOSAR_DEM_DTC_TRANSLATION;
}

Std_ReturnType
Dem_GetDTCSeverityAvailabilityMask(uint8 ClientId,
                                   Dem_DTCSeverityType *DTCSeverityMask)
{
    if (!Dem_ReadReady(0xb2u, ClientId, DTCSeverityMask != NULL_PTR)) {
        return E_NOT_OK;
    }
    /* Repeated links of a combined DTC contribute the same bits. */
    Dem_DTCSeverityType mask = DEM_SEVERITY_NO_SEVERITY;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        mask |= Dem_Severity(Aosar_DemEventDtcs[i].DtcIndex);
    }
    *DTCSeverityMask = mask;
    return E_OK;
}

Std_ReturnType
Dem_GetDTCStatusAvailabilityMask(uint8 ClientId,
                                 Dem_UdsStatusByteType *DTCStatusMask,
                                 Dem_DTCOriginType DTCOrigin)
{
    const uint32 memory =
        Dem_ReadOrigin(0x16u, ClientId, DTCOrigin, DTCStatusMask != NULL_PTR);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        return E_NOT_OK;
    }
    *DTCStatusMask = Aosar_DemMemories[memory].StatusMask;
    return E_OK;
}

#ifdef AOSAR_DEM_EXTENDED_ELEMENT_COUNT
boolean Dem_Overflow(uint32 memory)
{
    return Dem_Memories[memory].Overflow;
}
#endif /* defined(AOSAR_DEM_EXTENDED_ELEMENT_COUNT) */

Std_ReturnType Dem_GetEventMemoryOverflow(uint8 ClientId,
                                          Dem_DTCOriginType DTCOrigin,
                                          boolean *OverflowIndication)
{
    const uint32 memory = Dem_ReadOrigin(0x32u, ClientId, DTCOrigin,
                                         OverflowIndication != NULL_PTR);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        return E_NOT_OK;
    }
    *OverflowIndication = Dem_Memories[memory].Overflow;
    return E_OK;
}

Std_ReturnType
Dem_GetNumberOfEventMemoryEntries(uint8 ClientId, Dem_DTCOriginType DTCOrigin,
                                  uint8 *NumberOfEventMemoryEntries)
{
    const uint32 memory = Dem_ReadOrigin(
        0x35u, ClientId, DTCOrigin, NumberOfEventMemoryEntries != NULL_PTR);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        return E_NOT_OK;
    }
    *NumberOfEventMemoryEntries = Dem_Memories[memory].Count;
    return E_OK;
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

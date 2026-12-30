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
#include "Dem_StatusConfig.h"
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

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

#ifdef AOSAR_DEM_OCCURRENCE
uint8 Dem_Occurrence(uint32 dtc)
{
    const Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    const uint32 pos = Dem_Position(state, dtc);
    return (pos < state->Count) ? state->Occurrences[pos] : 0u;
}
#endif /* defined(AOSAR_DEM_OCCURRENCE) */

static void Dem_Remove(Dem_MemoryStateType *state, uint32 pos)
{
    if (pos < state->Count) {
        --state->Count;
        for (uint32 i = pos; i < state->Count; ++i) {
            state->Codes[i] = state->Codes[i + 1u];
#ifdef AOSAR_DEM_OCCURRENCE
            state->Occurrences[i] = state->Occurrences[i + 1u];
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        }
    }
}

void Dem_FreeEntry(uint32 dtc)
{
    Dem_MemoryStateType *state = &Dem_Memories[Dem_MemoryOf(dtc)];
    Dem_Remove(state, Dem_Position(state, dtc));
}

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
#ifdef AOSAR_DEM_OCCURRENCE
    /* SWS_Dem_00523. Every admission starts a fresh entry. */
    uint8 occurrences = 1u;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    if (present) {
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
        Dem_Remove(state, pos);
    } else if (state->Count >= cfg->Capacity) {
        state->Overflow = TRUE;
        pos = Dem_Victim(state, cfg->Displacement, dtc);
        if (pos == state->Count) {
            return;
        }
        victim = state->Codes[pos];
        Dem_Displace(victim);
        Dem_Remove(state, pos);
    } else {
        /* A new code fits without replacement. */
    }
    /* Every caller supplies a mapped DTC. Even when Capacity exceeds
     * DEM_ENTRY_LIMIT a new distinct mapping has room in the prefix. */
    state->Codes[state->Count] = (uint16)dtc;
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

static uint32 Dem_ReadOrigin(uint8 api, uint8 client, Dem_DTCOriginType origin,
                             boolean provided)
{
    if (!Dem_Client(api, client)) {
        return AOSAR_DEM_DTC_MEMORY_COUNT;
    }
    if (!provided) {
        Dem_Error(api, DEM_E_PARAM_POINTER);
        return AOSAR_DEM_DTC_MEMORY_COUNT;
    }
    const uint32 memory = Dem_Memory(origin);
    if (memory == (AOSAR_DEM_DTC_MEMORY_COUNT)) {
        Dem_Error(api, DEM_E_PARAM_DATA);
    }
    return memory;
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

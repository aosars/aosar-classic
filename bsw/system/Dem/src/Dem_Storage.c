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
 * @file Dem_Storage.c
 * @brief Little-endian DMC records in permanent NvM RAM.
 */

#include "Dem_Storage.h"
#include "Aosar_DemNvM_Cfg.h"
#include "Dem.h"
#include "Dem_Cfg.h"
#ifdef AOSAR_NATIVE_DEM_STATUS
#include "Dem_Status.h"
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
#include "NvM.h"
#include "SchM_NvM.h"
#include "Std_Types.h"

/* A state-only image needs storage only when native status is selected. */
#ifdef DEM_HAS_STORAGE
#ifdef AOSAR_DEM_NVM_STATE_VERSION
#define DEM_IMAGE_VERSION (AOSAR_DEM_NVM_STATE_VERSION)
#define DEM_HEADER_BYTES  14u
#else
#define DEM_IMAGE_VERSION 1u
#define DEM_HEADER_BYTES  10u
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */
#define DEM_CRC_OFFSET ((AOSAR_DEM_NVM_BYTES) - 4u)

#define DEM_START_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

/* Mark repairs and changed bytes. Clear only after a successful commit. */
static boolean Dem_Dirty;
#ifdef DEM_HAS_IMMEDIATE
/* One rollback image, only in the first-occurrence profile. */
static uint8 Dem_Backup[AOSAR_DEM_NVM_BYTES];
#endif /* defined(DEM_HAS_IMMEDIATE) */

#define DEM_STOP_SEC_VAR_CLEARED_UNSPECIFIED
#include "Dem_MemMap.h"

#define DEM_START_SEC_CODE
#include "Dem_MemMap.h"

/* The serial host backend completes a queued request in one invocation. */
static boolean Dem_Completed(void)
{
    NvM_RequestResultType result;
    NvM_MainFunction();
    return (NvM_GetErrorStatus(NvM_Block.Id, &result) == E_OK) &&
           (result == NVM_REQ_OK);
}

static uint32 Dem_Read(uint32 offset, uint32 bytes)
{
    uint32 value = 0u;
    for (uint32 i = 0u; i < bytes; ++i) {
        value |= (uint32)NvM_Block.Ram[offset + i] << (8u * i);
    }
    return value;
}

static void Dem_Write(uint32 offset, uint32 bytes, uint32 value)
{
    for (uint32 i = 0u; i < bytes; ++i) {
        NvM_Block.Ram[offset + i] = (uint8)(value & 0xffu);
        value >>= 8u;
    }
}

/* CRC-32/ISO-HDLC covers the complete record and zero padding. */
static uint32 Dem_Checksum(void)
{
    uint32 crc = 0xffffffffu;
    for (uint32 i = 0u; i < DEM_CRC_OFFSET; ++i) {
        crc ^= (uint32)NvM_Block.Ram[i];
        for (uint32 bit = 0u; bit < 8u; ++bit) {
            const uint32 mask = ((crc & 1u) != 0u) ? 0xedb88320u : 0u;
            crc = (crc >> 1u) ^ mask;
        }
    }
    return crc ^ 0xffffffffu;
}

#ifdef DEM_HAS_COUNTER_SLOTS
static sint16 Dem_Decode(uint32 slot)
{
    const sint32 raw =
        (sint32)Dem_Read(DEM_HEADER_BYTES + (4u * slot) + 2u, 2u);
    return (sint16)((raw >= 32768) ? (raw - 65536) : raw);
}

#endif /* defined(DEM_HAS_COUNTER_SLOTS) */

#ifdef AOSAR_NATIVE_DEM_STATUS
/* DMC v2-v5 and v9-v20 share a prefix. Empty sections occupy no
 * bytes. Check the exact version and record size in Dem_StatusConfig. */
#define DEM_CYCLE_OFFSET (14u + (4u * (AOSAR_DEM_NVM_COUNT)))
#define DEM_EVENT_OFFSET (DEM_CYCLE_OFFSET + (2u * (AOSAR_DEM_CYCLE_COUNT)))
#if (defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)) || \
    defined(AOSAR_DEM_DTC_AGING_COUNT) || \
    defined(AOSAR_DEM_INDICATOR_LINK_COUNT)
#define DEM_FIRST_OFFSET \
    (DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * (AOSAR_DEM_EVENT_COUNT)))
#endif /* Stored DTC or indicator state */
#if defined(AOSAR_DEM_DTC_AGING_COUNT) || \
    defined(AOSAR_DEM_INDICATOR_LINK_COUNT)
#define DEM_AGE_OFFSET (DEM_FIRST_OFFSET + DEM_FIRST_ROWS)
#endif /* Stored aging or indicator state */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
#define DEM_LAMP_OFFSET (DEM_AGE_OFFSET + (2u * DEM_AGING_ROWS))
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
/* Each origin has count, overflow and Capacity slots. Optional tails
 * hold frames, candidates, external records, FDC peaks and cycle counts. */
#define DEM_COUNT_OFFSET     ((AOSAR_DEM_NVM_RECORD) - 4u - DEM_COUNT_BYTES)
#define DEM_PEAK_OFFSET      (DEM_COUNT_OFFSET - DEM_FDC_BYTES)
#define DEM_EXT_FLAGS        (DEM_PEAK_OFFSET - DEM_EXTERNAL_BYTES)
#define DEM_CANDIDATE_OFFSET (DEM_EXT_FLAGS - DEM_PRESTORE_BYTES)
#define DEM_ENTRY_OFFSET \
    (DEM_CANDIDATE_OFFSET - DEM_FRAME_BYTES - DEM_ENTRY_BYTES)

static uint32 Dem_OriginOffset(uint32 memory)
{
    uint32 offset = DEM_ENTRY_OFFSET;
    for (uint32 i = 0u; i < memory; ++i) {
        offset +=
            2u + (DEM_ENTRY_STRIDE * (uint32)Aosar_DemMemories[i].Capacity);
    }
    return offset;
}

#ifdef AOSAR_DEM_NVM_CYCLE_BASE
/* The tail follows the same slot order without the two origin bytes. */
static uint32 Dem_CountRow(uint32 memory, uint32 pos)
{
    uint32 index = pos;
    for (uint32 i = 0u; i < memory; ++i) {
        index += Aosar_DemMemories[i].Capacity;
    }
    return DEM_COUNT_OFFSET + (index * (AOSAR_DEM_NVM_CYCLE_STRIDE));
}

static boolean Dem_ValidCounts(uint32 row, boolean occupied)
{
    const uint8 last = NvM_Block.Ram[row];
    const uint8 first = NvM_Block.Ram[row + 1u];
    const uint8 failed = NvM_Block.Ram[row + 2u];
    if ((!occupied && (first != 0u)) || (last > first) || (failed > first)) {
        return FALSE;
    }
#ifdef AOSAR_DEM_TESTED_CYCLES
    const uint8 testedLast = NvM_Block.Ram[row + 3u];
    const uint8 testedFirst = NvM_Block.Ram[row + 4u];
    if ((testedFirst > first) || (failed > testedFirst) ||
        (testedLast > last) || (testedLast > testedFirst)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
    return TRUE;
}
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

static uint32 Dem_Slot(uint32 offset, uint32 pos)
{
    return offset + 2u + (DEM_ENTRY_STRIDE * pos);
}

static uint32 Dem_Key(uint32 offset, uint32 pos)
{
    return Dem_Read(Dem_Slot(offset, pos), 2u);
}

/* Only inspect a prefix after its count has been validated. */
static boolean Dem_Contains(uint32 offset, uint32 count, uint32 key)
{
    for (uint32 i = 0u; i < count; ++i) {
        if (Dem_Key(offset, i) == key) {
            return TRUE;
        }
    }
    return FALSE;
}

#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
#define DEM_EXT_GATES (DEM_EXT_FLAGS + (AOSAR_DEM_EXTERNAL_RECORD_COUNT))
#define DEM_EXT_DATA  (DEM_EXT_GATES + (AOSAR_DEM_DTC_COUNT))

static uint32 Dem_ExternalEnd(uint32 record)
{
    return ((record + 1u) < (AOSAR_DEM_EXTERNAL_RECORD_COUNT))
               ? Aosar_DemExternalRecords[record + 1u].Offset
               : (AOSAR_DEM_EXTERNAL_BYTES);
}

/* SWS_Dem_00339, SWS_Dem_00811. A cycle gate may outlive its entry.
 * A sample requires a saved key, including when every byte is zero. */
static boolean Dem_ValidSavedExternal(void)
{
    for (uint32 dtc = 0u; dtc < (AOSAR_DEM_DTC_COUNT); ++dtc) {
        const uint8 gate = NvM_Block.Ram[DEM_EXT_GATES + dtc];
        if ((gate > 1u) ||
            ((gate != 0u) && !Dem_ExternalRequested(dtc, DEM_EXT_THRESHOLD))) {
            return FALSE;
        }
        const uint32 end = Dem_ExternalStart(dtc + 1u);
        boolean resident = FALSE;
        for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
            const uint8 flag = NvM_Block.Ram[DEM_EXT_FLAGS + i];
            if (flag == 0u) {
                const uint32 stop = Dem_ExternalEnd(i);
                for (uint32 j = Aosar_DemExternalRecords[i].Offset; j < stop;
                     ++j) {
                    if (NvM_Block.Ram[DEM_EXT_DATA + j] != 0u) {
                        return FALSE;
                    }
                }
            } else if (flag != 1u) {
                return FALSE;
            } else if (!resident) {
                const uint32 origin = Dem_OriginOffset(Dem_MemoryOf(dtc));
                if (!Dem_Contains(origin, NvM_Block.Ram[origin], dtc + 1u)) {
                    return FALSE;
                }
                resident = TRUE;
            } else {
                /* The same key owns every record in this range. */
            }
        }
    }
    return TRUE;
}
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */

#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
#define DEM_FRAME_COUNT_OFFSET (DEM_ENTRY_OFFSET + DEM_ENTRY_BYTES)
#define DEM_FLAGS_OFFSET       (DEM_FRAME_COUNT_OFFSET + (AOSAR_DEM_DTC_COUNT))
#define DEM_CAPTURE_OFFSET     (DEM_FLAGS_OFFSET + DEM_FRAME_FLAGS)
#define DEM_DATA_OFFSET        (DEM_CAPTURE_OFFSET + DEM_FRAME_CYCLES)

static boolean Dem_EmptyFrameBytes(uint32 start, uint32 end)
{
    for (uint32 i = start; i < end; ++i) {
        if (NvM_Block.Ram[DEM_DATA_OFFSET + i] != 0u) {
            return FALSE;
        }
    }
    return TRUE;
}

/* SWS_Dem_00339. Check ownership against the validated on-disk slots,
 * never live entries. A resident can lack a sample until a TF edge. */
static boolean Dem_ValidSavedFrames(void)
{
    uint32 start = 0u;
    for (uint32 dtc = 0u; dtc < (AOSAR_DEM_DTC_COUNT); ++dtc) {
        const uint32 end = Dem_FrameOffset(dtc + 1u);
        const uint8 count = NvM_Block.Ram[DEM_FRAME_COUNT_OFFSET + dtc];
#ifdef DEM_FRAME_FDC
        /* A release need not end the operation cycle. A set gate can
         * outlive its slot but must belong to an FDC record owner. */
        const uint8 captured = NvM_Block.Ram[DEM_CAPTURE_OFFSET + dtc];
        if ((captured > 1u) ||
            ((captured != 0u) &&
             !Dem_FrameRequested(dtc, DEM_FRAME_THRESHOLD))) {
            return FALSE;
        }
#endif /* defined(DEM_FRAME_FDC) */
        if (count != 0u) {
            const uint32 origin = Dem_OriginOffset(Dem_MemoryOf(dtc));
            if ((count > Dem_FrameLimit(dtc)) || (start == end) ||
                !Dem_Contains(origin, NvM_Block.Ram[origin], dtc + 1u)) {
                return FALSE;
            }
        }
        const uint32 width = Dem_FrameWidth(dtc, end - start);
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
        if (Dem_ConfiguredFrames(dtc)) {
            const uint32 stop = Dem_RecordStart(dtc + 1u);
            uint32 valid = 0u;
            for (uint32 i = Dem_RecordStart(dtc); i < stop; ++i) {
                const uint8 flag = NvM_Block.Ram[DEM_FLAGS_OFFSET + i];
                if ((flag > 1u) ||
                    ((flag == 0u) &&
                     !Dem_EmptyFrameBytes(start, start + width))) {
                    return FALSE;
                }
                valid += flag;
                start += width;
            }
            if (valid != count) {
                return FALSE;
            }
            continue;
        }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
        if (!Dem_EmptyFrameBytes(start + ((uint32)count * width), end)) {
            return FALSE;
        }
        start = end;
    }
    return TRUE;
}
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

/* A test failure without pending, or a lamp count without pending
 * or healing, can belong to a displaced member. Its retained bit 5
 * alone cannot justify a resident entry after overflow. */
static boolean Dem_DisplacedMember(uint32 event)
{
    const uint32 offset = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * event);
    const uint8 bits = NvM_Block.Ram[offset + 2u];
    if ((bits & DEM_UDS_STATUS_PDTC) != 0u) {
        return FALSE;
    }
    if ((bits & (DEM_UDS_STATUS_TF | DEM_UDS_STATUS_TFTOC)) != 0u) {
        return TRUE;
    }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = Dem_FirstLamp(event); Dem_LampOf(i, event); ++i) {
        const uint32 lamp = DEM_LAMP_OFFSET + (2u * i);
        if ((NvM_Block.Ram[lamp] != 0u) &&
            (((bits & DEM_UDS_STATUS_TFSLC) == 0u) ||
             (NvM_Block.Ram[lamp + 1u] == 0u))) {
            return TRUE;
        }
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
    return FALSE;
}

/* A stored FDC snapshot can justify a slot before any member fails.
 * A cycle gate alone cannot, since it survives release of the entry. */
static boolean Dem_PreliminarySlot(uint32 dtc)
{
    if (Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger ==
        AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD) {
        return TRUE;
    }
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    const uint32 stop = Dem_ExternalStart(dtc + 1u);
    for (uint32 i = Dem_ExternalStart(dtc); i < stop; ++i) {
        if ((Aosar_DemExternalRecords[i].Trigger == DEM_EXT_THRESHOLD) &&
            (NvM_Block.Ram[DEM_EXT_FLAGS + i] == 1u)) {
            return TRUE;
        }
    }
#elif defined(AOSAR_DEM_EXTERNAL_RECORD_COUNT)
    /* A RAM record can admit a cleared DTC while its stored frame is
     * still inhibited. The volatile sample leaves no validity bit. */
    if (Dem_ExternalRequested(dtc, DEM_EXT_THRESHOLD)) {
        return TRUE;
    }
#endif /* External threshold source */
#if defined(DEM_FRAME_FDC) && defined(AOSAR_DEM_NVM_FREEZE_BYTES)
    const uint32 end = Dem_RecordStart(dtc + 1u);
    boolean sampled = FALSE;
    for (uint32 i = Dem_RecordStart(dtc); i < end; ++i) {
        if (Aosar_DemFreezeRecords[i].Trigger == DEM_FRAME_THRESHOLD) {
            if (NvM_Block.Ram[DEM_FLAGS_OFFSET + i] != 1u) {
                return FALSE;
            }
            sampled = TRUE;
        }
    }
    return sampled;
#elif defined(DEM_FRAME_FDC)
    return Dem_FrameRequested(dtc, DEM_FRAME_THRESHOLD);
#else
    return FALSE;
#endif /* Stored or volatile FDC frames */
}

/* A resident must have a mapped member. Only FDC can precede a failure. */
static boolean Dem_ValidResident(uint32 memory, uint32 dtc)
{
    if ((dtc >= (AOSAR_DEM_DTC_COUNT)) || (Dem_MemoryOf(dtc) != memory)) {
        return FALSE;
    }
    const boolean preliminary = Dem_PreliminarySlot(dtc);
    const Aosar_DemStorageTriggerType trigger =
        Aosar_DemMemories[memory].Trigger;
    const uint8 mask = (trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED)
                           ? DEM_UDS_STATUS_CDTC
                           : DEM_UDS_STATUS_TFSLC;
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == dtc) {
            const uint32 event = link->EventIndex;
            const uint32 row = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * event);
            const uint8 bits = NvM_Block.Ram[row + 2u];
            if (preliminary ||
                (((bits & mask) != 0u) && !Dem_DisplacedMember(event))) {
                return TRUE;
            }
        }
    }
    return FALSE;
}

static boolean Dem_ValidEntries(void)
{
    uint16 mapped[AOSAR_DEM_DTC_MEMORY_COUNT] = { 0u };
    Dem_CountMapped(mapped);
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        const uint32 offset = Dem_OriginOffset(i);
        const uint32 count = NvM_Block.Ram[offset];
        const uint8 overflow = NvM_Block.Ram[offset + 1u];
        const uint32 capacity = Aosar_DemMemories[i].Capacity;
        if ((count > capacity) || (count > mapped[i]) || (overflow > 1u) ||
            ((overflow != 0u) && (mapped[i] <= capacity))) {
            return FALSE;
        }
        for (uint32 j = 0u; j < capacity; ++j) {
            const uint32 key = Dem_Key(offset, j);
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
            if (!Dem_ValidCounts(Dem_CountRow(i, j), j < count)) {
                return FALSE;
            }
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
#ifdef AOSAR_DEM_OCCURRENCE
            if ((j < count) !=
                (NvM_Block.Ram[Dem_Slot(offset, j) + 2u] != 0u)) {
                return FALSE;
            }
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
            if (j < count) {
                if ((key == 0u) || Dem_Contains(offset, j, key) ||
                    !Dem_ValidResident(i, key - 1u)) {
                    return FALSE;
                }
            } else if (key != 0u) {
                return FALSE;
            } else {
                /* Unoccupied slot. */
            }
        }
    }
    return TRUE;
}

/* A failed or confirmed history may outlive its entry after overflow.
 * With aging, Dem_ValidAge checks the phase against the ordered list. */
static boolean Dem_MissingEntry(uint32 index, uint8 bits)
{
    const uint32 dtc = Dem_EventDtc(index);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return FALSE;
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if (Dem_AgingIndex(dtc) < (AOSAR_DEM_DTC_AGING_COUNT)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    const uint32 memory = Dem_MemoryOf(dtc);
    const uint32 offset = Dem_OriginOffset(memory);
    const boolean confirmed =
        Aosar_DemMemories[memory].Trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED;
    const uint8 mask = confirmed ? DEM_UDS_STATUS_CDTC : DEM_UDS_STATUS_TFSLC;
    return ((bits & mask) != 0u) && (NvM_Block.Ram[offset + 1u] == 0u) &&
           !Dem_Contains(offset, NvM_Block.Ram[offset], dtc + 1u);
}

/* A displaced victim keeps its monitor and lamp progress. This
 * exception never applies to NONE or to an unrelated origin. */
static boolean Dem_DisplacedHistory(uint32 event, uint8 bits)
{
    const uint32 dtc = Dem_EventDtc(event);
    if (dtc == (AOSAR_DEM_DTC_COUNT)) {
        return FALSE;
    }
    const uint32 memory = Dem_MemoryOf(dtc);
    const uint8 invalid =
        DEM_UDS_STATUS_TNCSLC | DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_PDTC;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const boolean clear = AOSAR_DEM_AGING_CLEAR_TFSLC;
#else
    const boolean clear = FALSE;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    return ((bits & invalid) == 0u) &&
           (((bits & DEM_UDS_STATUS_TFSLC) == 0u) == clear) &&
           (Aosar_DemMemories[memory].Displacement !=
            AOSAR_DEM_DISPLACEMENT_NONE) &&
           (NvM_Block.Ram[Dem_OriginOffset(memory) + 1u] != 0u);
}
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */

/* External indicator requests must be reasserted after initialization
 * (SWS_Dem_00833, SWS_Dem_00834). Only the native state owner interprets
 * this bit, and only after the complete image passes its CRC check. */
static uint8 Dem_StoredBits(uint8 bits)
{
    return bits & (0xffu ^ DEM_UDS_STATUS_WIR);
}

#ifdef AOSAR_DEM_DTC_AGING_COUNT
/* Every retired pending bit belongs to a DTC with an aging policy. */
static boolean Dem_RetiredMember(uint32 event)
{
    return Dem_AgingIndex(Dem_EventDtc(event)) < (AOSAR_DEM_DTC_AGING_COUNT);
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

static boolean Dem_ValidHistory(uint32 index)
{
    const uint32 offset = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * index);
    const Aosar_DemEventCycleType *rule = &Aosar_DemEventCycles[index];
    const uint8 bits = Dem_StoredBits(NvM_Block.Ram[offset + 2u]);
    const uint8 previous = NvM_Block.Ram[offset + 3u];
    const uint8 threshold = NvM_Block.Ram[offset + 4u];
    if ((Dem_Read(offset, 2u) != rule->EventId) || (threshold == 0u) ||
        (!rule->Adaptable && (threshold != rule->ConfirmationThreshold))) {
        return FALSE;
    }
#if defined(AOSAR_DEM_INDICATOR_LINK_COUNT) || \
    defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    /* No layout persists an external WIR. */
    if (NvM_Block.Ram[offset + 2u] != bits) {
        return FALSE;
    }
#endif /* AOSAR_DEM_INDICATOR_LINK_COUNT or AOSAR_DEM_NVM_ENTRY_COUNT */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if (NvM_Block.Ram[offset + 5u] != 0u) {
        const uint8 invalid =
            DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_TF | DEM_UDS_STATUS_TNCSLC;
        return (NvM_Block.Ram[offset + 5u] == 1u) && ((bits & invalid) == 0u) &&
               (previous == 0u) && ((bits & DEM_UDS_STATUS_PDTC) != 0u) &&
               (((bits & DEM_UDS_STATUS_TFSLC) == 0u) ==
                AOSAR_DEM_AGING_CLEAR_TFSLC) &&
               (((bits & DEM_UDS_STATUS_TFTOC) == 0u) ||
                (rule->Recoverable &&
                 ((bits & DEM_UDS_STATUS_TNCTOC) == 0u))) &&
               Dem_RetiredMember(index);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    const boolean current = (bits & DEM_UDS_STATUS_TFTOC) != 0u;
    const boolean failed = (bits & DEM_UDS_STATUS_TF) != 0u;
    const boolean pending = (bits & DEM_UDS_STATUS_PDTC) != 0u;
    const boolean untested = (bits & DEM_UDS_STATUS_TNCTOC) != 0u;
    if ((current && (untested || (!failed && !rule->Recoverable))) ||
        (failed && !current && !untested)) {
        return FALSE;
    }
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    if (Dem_MissingEntry(index, bits)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    if ((current || failed) && !pending) {
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
        return (previous == 0u) && Dem_DisplacedHistory(index, bits);
#else
        return FALSE;
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    }
    if ((bits & DEM_UDS_STATUS_TFSLC) == 0u) {
        return (previous == 0u) && ((bits == DEM_INITIAL_UDS) || (bits == 0u) ||
                                    (bits == DEM_UDS_STATUS_TNCTOC));
    }
    if ((bits & DEM_UDS_STATUS_TNCSLC) != 0u) {
        return FALSE;
    }
    if ((bits & DEM_UDS_STATUS_CDTC) != 0u) {
        return previous == 0u;
    }
    const uint32 trips = (uint32)previous + (current ? 1u : 0u);
    return (trips < threshold) && (pending == (trips != 0u));
}

#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
static boolean Dem_ValidOccurrence(uint32 index)
{
    const uint32 dtc = Aosar_DemImmediateDtcs[index];
    const uint8 flag = NvM_Block.Ram[DEM_FIRST_OFFSET + index];
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const uint32 age = Dem_AgingIndex(dtc);
    if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
        const uint8 phase = NvM_Block.Ram[DEM_AGE_OFFSET + (2u * age)];
        return ((phase == DEM_AGE_WAITING) || (phase == DEM_AGE_PASSED))
                   ? (flag == 1u)
                   : (flag == 0u);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    const Aosar_DemStorageTriggerType trigger =
        Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger;
    const uint8 mask = (trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED)
                           ? DEM_UDS_STATUS_CDTC
                           : DEM_UDS_STATUS_TFSLC;
    uint8 bits = 0u;
    for (uint32 j = 0u; j < (AOSAR_DEM_EVENT_DTC_COUNT); ++j) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[j];
        if (link->DtcIndex == dtc) {
            bits |= NvM_Block
                        .Ram[DEM_EVENT_OFFSET +
                             (DEM_EVENT_BYTES * (uint32)link->EventIndex) + 2u];
        }
    }
    /* Only an FDC threshold can trigger storage before a failure. */
    return ((bits & mask) != 0u)
               ? (flag == 1u)
               : ((flag == 0u) || ((flag == 1u) && Dem_FdcSource(dtc)));
}
#endif /* First-occurrence flags in DMC v3 through v5 */

#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
static boolean Dem_ValidLamp(uint32 i)
{
    const Aosar_DemIndicatorBindingType *row = &Aosar_DemIndicatorBindings[i];
    const uint32 event =
        DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * (uint32)row->EventIndex);
    const uint8 bits = NvM_Block.Ram[event + 2u];
    const uint32 offset = DEM_LAMP_OFFSET + (2u * i);
    const uint8 failures = NvM_Block.Ram[offset];
    const uint8 healing = NvM_Block.Ram[offset + 1u];
    const boolean active = failures == row->FailureThreshold;
    const boolean failed = (bits & DEM_UDS_STATUS_TF) != 0u;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    if ((NvM_Block.Ram[event + 5u] != 0u) && (failures != 0u)) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    /* A clean cycle clears pending and any partial activation together.
     * Displacement clears pending independently of lamp healing. */
    const boolean history = (bits & DEM_UDS_STATUS_TFSLC) != 0u;
    const boolean pending = (bits & DEM_UDS_STATUS_PDTC) != 0u;
    if ((failures != 0u) && (!history || (!pending && (healing == 0u)))) {
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
        if (!Dem_DisplacedHistory(row->EventIndex, bits)) {
            return FALSE;
        }
#else
        return FALSE;
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    }
    /* A reset can clear TF without qualifying the pass that
     * would extinguish a zero-healing lamp. */
    const boolean untested = (bits & DEM_UDS_STATUS_TNCTOC) != 0u;
    return (failures <= row->FailureThreshold) &&
           (!failed || (failures > 0u)) &&
           (!active || failed || untested || !Dem_HealOnPass(row->EventIndex)) &&
           ((healing == 0u) ||
            (active && (healing < row->HealingThreshold) && !failed &&
             ((bits & DEM_UDS_STATUS_PDTC) == 0u)));
}
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */

#ifdef AOSAR_DEM_DTC_AGING_COUNT
/* Check the phase against the complete, unmasked group before restoring
 * any row. Only an FDC trigger may precede the first qualified result. */
static boolean Dem_ValidAge(uint32 i)
{
    const Aosar_DemAgingType *rule = &Aosar_DemAgingDtcs[i];
    const uint32 offset = DEM_AGE_OFFSET + (2u * i);
    const uint8 phase = NvM_Block.Ram[offset];
    const uint8 count = NvM_Block.Ram[offset + 1u];
    const boolean removed = phase == DEM_AGE_REMOVED;
    const boolean active =
        (phase == DEM_AGE_WAITING) || (phase == DEM_AGE_PASSED);
    if ((phase > DEM_AGE_REMOVED) || (count > rule->Threshold) ||
        (removed != (count == rule->Threshold)) ||
        ((phase < DEM_AGE_PASSED) && (count != 0u))) {
        return FALSE;
    }
    uint8 bits = 0u;
    boolean tested = FALSE;
    boolean retired = FALSE;
    boolean fresh = FALSE;
    boolean resetPossible = FALSE;
    for (uint32 j = 0u; j < (AOSAR_DEM_EVENT_DTC_COUNT); ++j) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[j];
        if (link->DtcIndex == rule->DtcIndex) {
            const uint32 index = link->EventIndex;
            const uint32 event = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * index);
            const uint8 status = NvM_Block.Ram[event + 2u];
            bits |= status;
            /* SWS_Dem_00187, 00489. A previously failed member can
             * remain pending and untested with TF reset, still awaiting
             * a qualified pass. Require all three bits on the same row. */
            const uint8 resetMask = DEM_UDS_STATUS_TFSLC | DEM_UDS_STATUS_PDTC |
                                    DEM_UDS_STATUS_TNCTOC;
            if ((status & resetMask) == resetMask) {
                resetPossible = TRUE;
            }
            if ((status & DEM_UDS_STATUS_TNCSLC) == 0u) {
                tested = TRUE;
            }
            if (NvM_Block.Ram[event + 5u] != 0u) {
                retired = TRUE;
            } else {
                if (removed && ((status & DEM_UDS_STATUS_PDTC) != 0u)) {
                    return FALSE;
                }
                if ((status & DEM_UDS_STATUS_TFSLC) != 0u) {
                    fresh = TRUE;
                }
            }
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
            for (uint32 k = Dem_FirstLamp(index); Dem_LampOf(k, index); ++k) {
                const uint8 value = NvM_Block.Ram[DEM_LAMP_OFFSET + (2u * k)];
                if ((count > 0u) &&
                    (value == Aosar_DemIndicatorBindings[k].FailureThreshold)) {
                    return FALSE;
                }
            }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
        }
    }
    const boolean failed = (bits & DEM_UDS_STATUS_TF) != 0u;
    const boolean confirmed = (bits & DEM_UDS_STATUS_CDTC) != 0u;
    const boolean history = (bits & DEM_UDS_STATUS_TFSLC) != 0u;
    const Aosar_DemStorageTriggerType trigger =
        Aosar_DemMemories[Dem_MemoryOf(rule->DtcIndex)].Trigger;
    const boolean fdc = Dem_FdcSource(rule->DtcIndex);
    if (((phase >= DEM_AGE_PASSED) && (!tested || failed)) ||
        ((phase == DEM_AGE_EMPTY) && retired && !fresh) ||
        (active && !fdc &&
         (!history ||
          ((phase == DEM_AGE_WAITING) && !failed && !resetPossible))) ||
        (removed && ((AOSAR_DEM_AGING_CLEAR_TFSLC && history) ||
                     (!AOSAR_DEM_AGING_CLEAR_TFSLC && !history && !fdc)))) {
        return FALSE;
    }
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    const uint32 origin = Dem_OriginOffset(Dem_MemoryOf(rule->DtcIndex));
    const uint32 key = (uint32)rule->DtcIndex + 1u;
    if (active != Dem_Contains(origin, NvM_Block.Ram[origin], key)) {
        return FALSE;
    }
    /* A rejected candidate or displaced victim may still have TF. */
    if ((phase == DEM_AGE_EMPTY) && (NvM_Block.Ram[origin + 1u] != 0u)) {
        return TRUE;
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    if (trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED) {
        return active == confirmed;
    }
    return active || (!failed && !confirmed && (removed || !history));
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
/* The validated event subset fixes both row order and individual widths.
 * A prestored sample needs neither a resident DTC nor a valid record. */

static uint32 Dem_CandidateWidth(uint32 dtc)
{
    return Dem_FrameWidth(dtc,
                          Dem_FrameOffset(dtc + 1u) - Dem_FrameOffset(dtc));
}

static boolean Dem_ValidCandidates(void)
{
    uint32 offset = DEM_CANDIDATE_OFFSET;
    uint32 occupied = 0u;
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_NVM_COUNT); ++i) {
        const uint32 event = Dem_FindEvent(Aosar_DemPrestoreNvMEvents[i]);
        const uint32 width = Dem_CandidateWidth(Dem_EventDtc(event));
        const uint8 valid = NvM_Block.Ram[offset];
        if (valid == 1u) {
            ++occupied;
        } else if (valid == 0u) {
            for (uint32 j = 0u; j < width; ++j) {
                if (NvM_Block.Ram[offset + 1u + j] != 0u) {
                    return FALSE;
                }
            }
        } else {
            return FALSE;
        }
        offset += 1u + width;
    }
    return occupied <= (AOSAR_DEM_PRESTORE_SLOTS);
}
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

static boolean Dem_ValidState(void)
{
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    if (!Dem_ValidCandidates()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
    if (!Dem_ValidEntries()) {
        return FALSE;
    }
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    if (!Dem_ValidSavedExternal()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    if (!Dem_ValidSavedFrames()) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        const uint32 offset = DEM_CYCLE_OFFSET + (2u * i);
        const uint8 flag = NvM_Block.Ram[offset + 1u];
        if ((NvM_Block.Ram[offset] != Aosar_DemCycles[i].Id) || (flag > 1u) ||
            ((flag != 0u) && !Aosar_DemCycles[i].Dependent)) {
            return FALSE;
        }
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        if (!Dem_ValidHistory(i)) {
            return FALSE;
        }
#ifdef AOSAR_DEM_NVM_FDC_BASE
        const uint32 peak = DEM_PEAK_OFFSET + (2u * i);
        if ((NvM_Block.Ram[peak] > NvM_Block.Ram[peak + 1u]) ||
            (NvM_Block.Ram[peak + 1u] > 127u)) {
            return FALSE;
        }
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        if (!Dem_ValidAge(i)) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INDICATOR_LINK_COUNT); ++i) {
        if (!Dem_ValidLamp(i)) {
            return FALSE;
        }
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        if (!Dem_ValidOccurrence(i)) {
            return FALSE;
        }
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
    return TRUE;
}
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

static boolean Dem_ValidImage(void)
{
    if ((Dem_Read(0u, 3u) != 0x434d44u) ||
        (NvM_Block.Ram[3] != DEM_IMAGE_VERSION) ||
        (Dem_Read(4u, 4u) != (AOSAR_DEM_NVM_CONFIG)) ||
        (Dem_Read(8u, 2u) != (AOSAR_DEM_NVM_COUNT)) ||
        (Dem_Read(DEM_CRC_OFFSET, 4u) != Dem_Checksum())) {
        return FALSE;
    }
#ifdef AOSAR_DEM_NVM_STATE_VERSION
    if ((Dem_Read(10u, 2u) != (AOSAR_DEM_NVM_CYCLES)) ||
        (Dem_Read(12u, 2u) != (AOSAR_DEM_NVM_EVENTS))) {
        return FALSE;
    }
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */
    for (uint32 i = (AOSAR_DEM_NVM_RECORD)-4u; i < DEM_CRC_OFFSET; ++i) {
        if (NvM_Block.Ram[i] != 0u) {
            return FALSE;
        }
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        const Aosar_DemNvMSlotType *slot = &Aosar_DemNvMSlots[i];
        const Aosar_DemEventConfigType *event =
            &Aosar_DemEvents[slot->EventIndex];
        const Aosar_DemCounterClassType *cfg =
            &Aosar_DemCounterClasses[event->ClassIndex];
        const sint16 value = Dem_Decode(i);
        if ((Dem_Read(DEM_HEADER_BYTES + (4u * i), 2u) != slot->EventId) ||
            (value < cfg->PassedThreshold) || (value > cfg->FailedThreshold)) {
            return FALSE;
        }
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    return Dem_ValidState();
#else
    return TRUE;
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
}

#ifdef DEM_OWNS_BLOCK
static void Dem_DefaultImage(void)
{
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_BYTES); ++i) {
        NvM_Block.Ram[i] = 0u;
    }
    Dem_Write(0u, 3u, 0x434d44u);
    NvM_Block.Ram[3] = DEM_IMAGE_VERSION;
    Dem_Write(4u, 4u, AOSAR_DEM_NVM_CONFIG);
    Dem_Write(8u, 2u, AOSAR_DEM_NVM_COUNT);
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        Dem_Write(DEM_HEADER_BYTES + (4u * i), 2u,
                  Aosar_DemNvMSlots[i].EventId);
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    Dem_Write(10u, 2u, AOSAR_DEM_CYCLE_COUNT);
    Dem_Write(12u, 2u, AOSAR_DEM_EVENT_COUNT);
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        NvM_Block.Ram[DEM_CYCLE_OFFSET + (2u * i)] = Aosar_DemCycles[i].Id;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const uint32 offset = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * i);
        Dem_Write(offset, 2u, Aosar_DemEvents[i].EventId);
        NvM_Block.Ram[offset + 2u] = DEM_INITIAL_UDS;
        NvM_Block.Ram[offset + 4u] =
            Aosar_DemEventCycles[i].ConfirmationThreshold;
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
}
#endif /* defined(DEM_OWNS_BLOCK) */

boolean Dem_Restore(void)
{
    if (NvM_ReadBlock(NvM_Block.Id, NULL_PTR) != E_OK) {
        return FALSE;
    }
    Dem_Dirty = !Dem_Completed() || !Dem_ValidImage();
    if (Dem_Dirty) {
#ifdef DEM_OWNS_BLOCK
        Dem_DefaultImage();
#else
        /* The external owner must recover its own state. */
        return FALSE;
#endif /* defined(DEM_OWNS_BLOCK) */
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        Dem_Counters[Aosar_DemNvMSlots[i].EventIndex] = Dem_Decode(i);
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    for (uint32 i = 0u; i < (AOSAR_DEM_EXTERNAL_RECORD_COUNT); ++i) {
        Dem_ExternalPresent[i] = NvM_Block.Ram[DEM_EXT_FLAGS + i] != 0u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        Dem_ExternalFdc[i] = NvM_Block.Ram[DEM_EXT_GATES + i] != 0u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EXTERNAL_BYTES); ++i) {
        Dem_ExternalData[i] = NvM_Block.Ram[DEM_EXT_DATA + i];
    }
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_COUNT); ++i) {
        Dem_FrameCount[i] = NvM_Block.Ram[DEM_FRAME_COUNT_OFFSET + i];
#ifdef DEM_FRAME_FDC
        Dem_FdcCaptured[i] = NvM_Block.Ram[DEM_CAPTURE_OFFSET + i] != 0u;
#endif /* defined(DEM_FRAME_FDC) */
    }
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_FREEZE_RECORD_COUNT); ++i) {
        Dem_FramePresent[i] = NvM_Block.Ram[DEM_FLAGS_OFFSET + i] != 0u;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_FREEZE_BYTES); ++i) {
        Dem_FrameData[i] = NvM_Block.Ram[DEM_DATA_OFFSET + i];
    }
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        const uint32 offset = Dem_OriginOffset(i);
        Dem_MemoryStateType *state = &Dem_Memories[i];
        state->Count = NvM_Block.Ram[offset];
        state->Overflow = NvM_Block.Ram[offset + 1u] != 0u;
        for (uint32 j = 0u; j < state->Count; ++j) {
            state->Codes[j] = (uint16)(Dem_Key(offset, j) - 1u);
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
            const uint32 row = Dem_CountRow(i, j);
            Dem_CycleCountsType *counts = &state->Cycles[j];
            counts->SinceLast = NvM_Block.Ram[row];
            counts->SinceFirst = NvM_Block.Ram[row + 1u];
            counts->Failed = NvM_Block.Ram[row + 2u];
#ifdef AOSAR_DEM_TESTED_CYCLES
            counts->TestedLast = NvM_Block.Ram[row + 3u];
            counts->TestedFirst = NvM_Block.Ram[row + 4u];
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
#elif defined(AOSAR_DEM_CYCLE_COUNTERS)
            state->Cycles[j] = (Dem_CycleCountsType){ 0u };
#endif /* Stored or volatile cycle counts */
#ifdef AOSAR_DEM_OCCURRENCE
            state->Occurrences[j] = NvM_Block.Ram[Dem_Slot(offset, j) + 2u];
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
        }
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_Qualified[i] =
            NvM_Block.Ram[DEM_CYCLE_OFFSET + (2u * i) + 1u] != 0u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const uint32 offset = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * i);
        Dem_History[i].Bits = Dem_StoredBits(NvM_Block.Ram[offset + 2u]);
        Dem_History[i].Previous = NvM_Block.Ram[offset + 3u];
        Dem_History[i].Threshold = NvM_Block.Ram[offset + 4u];
#ifdef AOSAR_DEM_NVM_FDC_BASE
        /* Early volatile reports can have peaked and reversed before Init. */
        const uint32 peak = DEM_PEAK_OFFSET + (2u * i);
        if (NvM_Block.Ram[peak] > Dem_History[i].CycleMax) {
            Dem_History[i].CycleMax = NvM_Block.Ram[peak];
        }
        if (NvM_Block.Ram[peak + 1u] > Dem_History[i].ClearMax) {
            Dem_History[i].ClearMax = NvM_Block.Ram[peak + 1u];
        }
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
        Dem_History[i].Retired = NvM_Block.Ram[offset + 5u] != 0u;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        const uint32 offset = DEM_AGE_OFFSET + (2u * i);
        Dem_Aging[i].Phase = NvM_Block.Ram[offset];
        Dem_Aging[i].Count = NvM_Block.Ram[offset + 1u];
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_INDICATOR_LINK_COUNT); ++i) {
        const uint32 offset = DEM_LAMP_OFFSET + (2u * i);
        Dem_Lamps[i].Failures = NvM_Block.Ram[offset];
        Dem_Lamps[i].Healing = NvM_Block.Ram[offset + 1u];
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_Occurred[i] = NvM_Block.Ram[DEM_FIRST_OFFSET + i] != 0u;
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    /* SWS_Dem_01322, SWS_Dem_01323. Restore only after layout, CRC,
     * pool capacity and all rows have passed validation. */
    uint32 offset = DEM_CANDIDATE_OFFSET;
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_NVM_COUNT); ++i) {
        const uint32 event = Dem_FindEvent(Aosar_DemPrestoreNvMEvents[i]);
        const uint32 width = Dem_CandidateWidth(Dem_EventDtc(event));
        if (NvM_Block.Ram[offset] != 0u) {
            Dem_RestoreCandidate(event, &NvM_Block.Ram[offset + 1u], width);
        }
        offset += 1u + width;
    }
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    return TRUE;
}

static boolean Dem_BlockReady(void)
{
    NvM_RequestResultType result;
    return (NvM_GetErrorStatus(NvM_Block.Id, &result) == E_OK) &&
           (result != NVM_REQ_PENDING);
}

static boolean Dem_QueueImage(void)
{
    Dem_Write(DEM_CRC_OFFSET, 4u, Dem_Checksum());
    return NvM_WriteBlock(NvM_Block.Id, NULL_PTR) == E_OK;
}

#ifdef DEM_OWNS_BLOCK
boolean Dem_StartInitialization(void)
{
    if (!Dem_BlockReady()) {
        return FALSE;
    }
    /* PreInit already reset the live state. Keep early reports out of
     * the initial image and leave them queued for normal processing. */
    Dem_DefaultImage();
    Dem_Dirty = TRUE;
    return Dem_QueueImage();
}

Std_ReturnType Dem_CheckInitialization(boolean finish)
{
    NvM_RequestResultType result;
    if (finish) {
        NvM_MainFunction();
    }
    if (NvM_GetErrorStatus(NvM_Block.Id, &result) != E_OK) {
        return E_NOT_OK;
    }
    if (result == NVM_REQ_PENDING) {
        return DEM_PENDING;
    }
    if (result != NVM_REQ_OK) {
        return E_NOT_OK;
    }
    Dem_Dirty = FALSE;
    return E_OK;
}
#endif /* defined(DEM_OWNS_BLOCK) */

static boolean Dem_Commit(void)
{
    if (Dem_Dirty) {
        if (!Dem_QueueImage()) {
            return FALSE;
        }
        if (!Dem_Completed()) {
            return FALSE;
        }
        Dem_Dirty = FALSE;
    }
    return TRUE;
}

#ifdef DEM_HAS_COUNTER_SLOTS
static void Dem_Encode(uint32 slot)
{
    const sint32 value = Dem_Counters[Aosar_DemNvMSlots[slot].EventIndex];
    if (value != Dem_Decode(slot)) {
        const sint32 raw = (value < 0) ? (value + 65536) : value;
        Dem_Write(DEM_HEADER_BYTES + (4u * slot) + 2u, 2u, (uint32)raw);
        Dem_Dirty = TRUE;
    }
}
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */

#ifdef AOSAR_NATIVE_DEM_STATUS
static void Dem_PutByte(uint32 offset, uint8 value)
{
    if (NvM_Block.Ram[offset] != value) {
        NvM_Block.Ram[offset] = value;
        Dem_Dirty = TRUE;
    }
}

#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
/* SWS_Dem_00468, SWS_Dem_00817. Only sampled external elements occupy
 * bytes. Removing a saved key leaves its committed cycle gate alone. */
static void Dem_EncodeExternal(uint32 dtc, boolean keep)
{
    if (keep) {
        Dem_PutByte(DEM_EXT_GATES + dtc, Dem_ExternalFdc[dtc] ? 1u : 0u);
    }
    const boolean live = keep && !Dem_RecordsRetired(dtc);
    const uint32 end = Dem_ExternalStart(dtc + 1u);
    for (uint32 i = Dem_ExternalStart(dtc); i < end; ++i) {
        const boolean valid = live && Dem_ExternalPresent[i];
        Dem_PutByte(DEM_EXT_FLAGS + i, valid ? 1u : 0u);
        const uint32 stop = Dem_ExternalEnd(i);
        for (uint32 j = Aosar_DemExternalRecords[i].Offset; j < stop; ++j) {
            Dem_PutByte(DEM_EXT_DATA + j, valid ? Dem_ExternalData[j] : 0u);
        }
    }
}
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */

#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
/* SWS_Dem_01320, SWS_Dem_01321. Publish new candidates at shutdown.
 * An immediate write only invalidates spent rows of its own key. */
static void Dem_EncodeCandidates(uint32 selected)
{
    const boolean shutdown = selected == (AOSAR_DEM_DTC_COUNT);
    uint32 offset = DEM_CANDIDATE_OFFSET;
    for (uint32 i = 0u; i < (AOSAR_DEM_PRESTORE_NVM_COUNT); ++i) {
        const uint32 event = Dem_FindEvent(Aosar_DemPrestoreNvMEvents[i]);
        const uint32 dtc = Dem_EventDtc(event);
        const uint32 width = Dem_CandidateWidth(dtc);
        if (shutdown || (dtc == selected)) {
            const uint8 *data = Dem_CandidateData(event);
            if (shutdown || (data == NULL_PTR)) {
                Dem_PutByte(offset, (data != NULL_PTR) ? 1u : 0u);
                for (uint32 j = 0u; j < width; ++j) {
                    Dem_PutByte(offset + 1u + j,
                                (data != NULL_PTR) ? data[j] : 0u);
                }
            }
        }
        offset += 1u + width;
    }
}
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */

#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
/* Change just this key. In particular, never flush a deferred sample
 * when a different key requests first storage. */
static void Dem_EncodeFrame(uint32 dtc, uint8 stored)
{
    const uint8 count = Dem_RecordsRetired(dtc) ? 0u : stored;
    uint32 start = Dem_FrameOffset(dtc);
    const uint32 end = Dem_FrameOffset(dtc + 1u);
    const uint32 width = Dem_FrameWidth(dtc, end - start);
    Dem_PutByte(DEM_FRAME_COUNT_OFFSET + dtc, count);
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        const uint32 stop = Dem_RecordStart(dtc + 1u);
        for (uint32 i = Dem_RecordStart(dtc); i < stop; ++i) {
            const boolean valid = (count != 0u) && Dem_FramePresent[i];
            Dem_PutByte(DEM_FLAGS_OFFSET + i, valid ? 1u : 0u);
            for (uint32 j = 0u; j < width; ++j) {
                Dem_PutByte(DEM_DATA_OFFSET + start,
                            valid ? Dem_FrameData[start] : 0u);
                ++start;
            }
        }
        return;
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
    const uint32 used = (uint32)count * width;
    for (uint32 i = start; i < end; ++i) {
        Dem_PutByte(DEM_DATA_OFFSET + i,
                    (i < (start + used)) ? Dem_FrameData[i] : 0u);
    }
}
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */

#ifdef AOSAR_DEM_NVM_CYCLE_BASE
static void Dem_EncodeCounts(uint32 memory, uint32 pos)
{
    const Dem_MemoryStateType *state = &Dem_Memories[memory];
    const uint32 row = Dem_CountRow(memory, pos);
    /* Capacity can exceed the number of allocated RAM entries. */
    Dem_CycleCountsType counts = { 0u };
    if (pos < state->Count) {
        counts = state->Cycles[pos];
    }
    Dem_PutByte(row, counts.SinceLast);
    Dem_PutByte(row + 1u, counts.SinceFirst);
    Dem_PutByte(row + 2u, counts.Failed);
#ifdef AOSAR_DEM_TESTED_CYCLES
    Dem_PutByte(row + 3u, counts.TestedLast);
    Dem_PutByte(row + 4u, counts.TestedFirst);
#endif /* defined(AOSAR_DEM_TESTED_CYCLES) */
}
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */

static void Dem_EncodeEvent(uint32 index)
{
    const uint32 offset = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * index);
    uint8 bits = Dem_StoredBits(Dem_History[index].Bits);
#ifdef AOSAR_DEM_EVENT_AVAILABILITY
    /* SWS_Dem_01110, 01111. Availability is volatile. The runtime zero
     * byte would incorrectly describe a completed test at restart. */
    if (!Dem_Available(index)) {
        bits = DEM_INITIAL_UDS;
    }
#endif /* defined(AOSAR_DEM_EVENT_AVAILABILITY) */
    Dem_PutByte(offset + 2u, bits);
    Dem_PutByte(offset + 3u, Dem_History[index].Previous);
    Dem_PutByte(offset + 4u, Dem_History[index].Threshold);
#ifdef AOSAR_DEM_NVM_FDC_BASE
    /* First storage visits just the admitted members. Shutdown visits all. */
    const uint32 peak = DEM_PEAK_OFFSET + (2u * index);
    Dem_PutByte(peak, Dem_History[index].CycleMax);
    Dem_PutByte(peak + 1u, Dem_History[index].ClearMax);
#endif /* defined(AOSAR_DEM_NVM_FDC_BASE) */
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    Dem_PutByte(offset + 5u, Dem_History[index].Retired ? 1u : 0u);
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
    for (uint32 i = Dem_FirstLamp(index); Dem_LampOf(i, index); ++i) {
        const uint32 lamp = DEM_LAMP_OFFSET + (2u * i);
        Dem_PutByte(lamp, Dem_Lamps[i].Failures);
        Dem_PutByte(lamp + 1u, Dem_Lamps[i].Healing);
    }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
}

#ifdef AOSAR_DEM_DTC_AGING_COUNT
static void Dem_EncodeAge(uint32 index)
{
    const uint32 offset = DEM_AGE_OFFSET + (2u * index);
    Dem_PutByte(offset, Dem_Aging[index].Phase);
    Dem_PutByte(offset + 1u, Dem_Aging[index].Count);
}
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

#if defined(DEM_HAS_IMMEDIATE) && defined(AOSAR_DEM_NVM_ENTRY_COUNT)
/* Apply only the removal to the committed rows. Never copy a victim's
 * subsequent monitor, counter, threshold or lamp changes from RAM. */
static void Dem_RemoveKey(uint32 dtc, boolean displaced)
{
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    Dem_EncodeFrame(dtc, 0u);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    Dem_EncodeExternal(dtc, FALSE);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
    uint8 mask = DEM_UDS_STATUS_CDTC | DEM_UDS_STATUS_PDTC;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    mask |= Dem_PolicyBit(AOSAR_DEM_AGING_CLEAR_TFSLC, DEM_UDS_STATUS_TFSLC);
    const uint32 age = Dem_AgingIndex(dtc);
    if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
        Dem_Write(DEM_AGE_OFFSET + (2u * age), 2u, 0u);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex != dtc) {
            continue;
        }
        const uint32 event = link->EventIndex;
        const uint32 row = DEM_EVENT_OFFSET + (DEM_EVENT_BYTES * event);
        if (displaced) {
            NvM_Block.Ram[row + 2u] &= (0xffu ^ mask);
        } else {
            NvM_Block.Ram[row + 2u] = DEM_INITIAL_UDS;
#ifdef AOSAR_DEM_INDICATOR_LINK_COUNT
            for (uint32 j = Dem_FirstLamp(event); Dem_LampOf(j, event); ++j) {
                Dem_Write(DEM_LAMP_OFFSET + (2u * j), 2u, 0u);
            }
#endif /* defined(AOSAR_DEM_INDICATOR_LINK_COUNT) */
        }
        NvM_Block.Ram[row + 3u] = 0u;
#ifdef AOSAR_DEM_DTC_AGING_COUNT
        NvM_Block.Ram[row + 5u] = 0u;
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    }
}

/* Project one admission onto the durable order. A shutdown-only clear,
 * aging or displacement can leave a full prefix with a vacant RAM slot.
 * Reuse just one obsolete key in that case. All live keys still fit
 * because the new code already owns a slot in the same origin. */
static void Dem_StoreKey(uint32 dtc, uint32 victim)
{
    const uint32 memory = Dem_MemoryOf(dtc);
    const uint32 offset = Dem_OriginOffset(memory);
    const uint32 count = NvM_Block.Ram[offset];
    const uint32 capacity = Aosar_DemMemories[memory].Capacity;
    uint32 removed = victim;
    if ((count == capacity) && !Dem_Contains(offset, count, victim + 1u) &&
        !Dem_Contains(offset, count, dtc + 1u)) {
        for (uint32 i = 0u; i < count; ++i) {
            const uint32 old = Dem_Key(offset, i) - 1u;
            if (!Dem_Stored(old)) {
                removed = old;
                break;
            }
        }
    }
    uint32 next = 0u;
    for (uint32 i = 0u; i < count; ++i) {
        const uint32 old = Dem_Key(offset, i) - 1u;
        if (old == removed) {
            /* A deferred or failed write can leave an earlier victim
             * here instead of the code just displaced in RAM. */
            const boolean displaced = Dem_WasDisplaced(old);
            if (displaced) {
                NvM_Block.Ram[offset + 1u] = 1u;
            }
            Dem_RemoveKey(old, displaced);
        } else if (old != dtc) {
            /* Move the saved slot. A survivor's live count is deferred. */
            if (next != i) {
                const uint32 saved =
                    Dem_Read(Dem_Slot(offset, i), DEM_ENTRY_STRIDE);
                Dem_Write(Dem_Slot(offset, next), DEM_ENTRY_STRIDE, saved);
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
                const uint32 src = Dem_CountRow(memory, i);
                const uint32 dst = Dem_CountRow(memory, next);
                for (uint32 k = 0u; k < (AOSAR_DEM_NVM_CYCLE_STRIDE); ++k) {
                    NvM_Block.Ram[dst + k] = NvM_Block.Ram[src + k];
                }
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
            }
            ++next;
        } else {
            /* Move a rearmed key to the end. */
        }
    }
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
    /* SWS_Dem_01237. New admissions start at zero. Also clear any
     * vacated row when a rearmed key and its victim were both saved. */
    for (uint32 i = next; i < count; ++i) {
        const uint32 row = Dem_CountRow(memory, i);
        for (uint32 k = 0u; k < (AOSAR_DEM_NVM_CYCLE_STRIDE); ++k) {
            NvM_Block.Ram[row + k] = 0u;
        }
    }
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
    const uint32 slot = Dem_Slot(offset, next);
    Dem_Write(slot, 2u, dtc + 1u);
#ifdef AOSAR_DEM_OCCURRENCE
    NvM_Block.Ram[slot + 2u] = 1u;
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
    ++next;
    NvM_Block.Ram[offset] = (uint8)next;
    if (next < count) {
        Dem_Write(Dem_Slot(offset, next), DEM_ENTRY_STRIDE, 0u);
    }
}
#endif /* Ordered entries with first storage */

#ifdef DEM_HAS_IMMEDIATE
/* Begin with the last valid image or the defaults after a reset or
 * repair. Exclude unrelated live changes and failed immediate writes. */
void Dem_StoreFirst(uint32 index, uint32 victim)
{
    if (!Dem_BlockReady()) {
        return;
    }
    const boolean dirty = Dem_Dirty;
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_BYTES); ++i) {
        Dem_Backup[i] = NvM_Block.Ram[i];
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    uint32 slot = 0u;
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_DTC_COUNT); ++i) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[i];
        if (link->DtcIndex == Aosar_DemImmediateDtcs[index]) {
            Dem_EncodeEvent(link->EventIndex);
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
            /* A deferred eviction can precede re-admission by another
             * member. Carry the evidence required by this member only. */
            if (Dem_DisplacedMember(link->EventIndex)) {
                const uint32 memory = Dem_MemoryOf(link->DtcIndex);
                NvM_Block.Ram[Dem_OriginOffset(memory) + 1u] = 1u;
            }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
#ifdef DEM_HAS_COUNTER_SLOTS
            while ((slot < (AOSAR_DEM_NVM_COUNT)) &&
                   (Aosar_DemNvMSlots[slot].EventIndex < link->EventIndex)) {
                ++slot;
            }
            if ((slot < (AOSAR_DEM_NVM_COUNT)) &&
                (Aosar_DemNvMSlots[slot].EventIndex == link->EventIndex)) {
                Dem_Encode(slot);
            }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
        }
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    const uint32 age = Dem_AgingIndex(Aosar_DemImmediateDtcs[index]);
    if (age < (AOSAR_DEM_DTC_AGING_COUNT)) {
        Dem_EncodeAge(age);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
    /* Clearing and retriggering can reproduce exactly the prior bytes. */
    Dem_Dirty = TRUE;
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    Dem_StoreKey(Aosar_DemImmediateDtcs[index], victim);
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    Dem_EncodeExternal(Aosar_DemImmediateDtcs[index], TRUE);
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    Dem_EncodeCandidates(Aosar_DemImmediateDtcs[index]);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    const uint32 dtc = Aosar_DemImmediateDtcs[index];
    /* SWS_Dem_01237. Later edges in this batch wait for shutdown. */
    uint8 count = (Dem_FrameCount[dtc] > 0u) ? 1u : 0u;
#ifdef AOSAR_DEM_FREEZE_RECORD_COUNT
    if (Dem_ConfiguredFrames(dtc)) {
        count = Dem_FrameCount[dtc];
    }
#endif /* defined(AOSAR_DEM_FREEZE_RECORD_COUNT) */
#ifdef DEM_FRAME_FDC
    Dem_PutByte(DEM_CAPTURE_OFFSET + dtc, Dem_FdcCaptured[dtc] ? 1u : 0u);
#endif /* defined(DEM_FRAME_FDC) */
    Dem_EncodeFrame(dtc, count);
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#else
    (void)victim;
    Dem_PutByte(DEM_FIRST_OFFSET + index, 1u);
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    if (!Dem_Commit()) {
        for (uint32 i = 0u; i < (AOSAR_DEM_NVM_BYTES); ++i) {
            NvM_Block.Ram[i] = Dem_Backup[i];
        }
        Dem_Dirty = dirty;
    }
}
#endif /* defined(DEM_HAS_IMMEDIATE) */

boolean Dem_Save(void)
{
    if (!Dem_BlockReady()) {
        return FALSE;
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        Dem_Encode(i);
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
#ifdef AOSAR_DEM_NVM_EXTERNAL_BYTES
    for (uint32 dtc = 0u; dtc < (AOSAR_DEM_DTC_COUNT); ++dtc) {
        Dem_EncodeExternal(dtc, TRUE);
    }
#endif /* defined(AOSAR_DEM_NVM_EXTERNAL_BYTES) */
#ifdef AOSAR_DEM_PRESTORE_NVM_COUNT
    Dem_EncodeCandidates(AOSAR_DEM_DTC_COUNT);
#endif /* defined(AOSAR_DEM_PRESTORE_NVM_COUNT) */
#ifdef AOSAR_DEM_NVM_FREEZE_BYTES
    for (uint32 dtc = 0u; dtc < (AOSAR_DEM_DTC_COUNT); ++dtc) {
#ifdef DEM_FRAME_FDC
        Dem_PutByte(DEM_CAPTURE_OFFSET + dtc, Dem_FdcCaptured[dtc] ? 1u : 0u);
#endif /* defined(DEM_FRAME_FDC) */
        Dem_EncodeFrame(dtc, Dem_FrameCount[dtc]);
    }
#endif /* defined(AOSAR_DEM_NVM_FREEZE_BYTES) */
#ifdef AOSAR_DEM_NVM_ENTRY_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_MEMORY_COUNT); ++i) {
        const uint32 offset = Dem_OriginOffset(i);
        const Dem_MemoryStateType *state = &Dem_Memories[i];
        Dem_PutByte(offset, state->Count);
        Dem_PutByte(offset + 1u, state->Overflow ? 1u : 0u);
        for (uint32 j = 0u; j < Aosar_DemMemories[i].Capacity; ++j) {
            const uint32 key =
                (j < state->Count) ? ((uint32)state->Codes[j] + 1u) : 0u;
            const uint32 slot = Dem_Slot(offset, j);
#ifdef AOSAR_DEM_NVM_CYCLE_BASE
            Dem_EncodeCounts(i, j);
#endif /* defined(AOSAR_DEM_NVM_CYCLE_BASE) */
#ifdef AOSAR_DEM_OCCURRENCE
            Dem_PutByte(slot + 2u,
                        (j < state->Count) ? state->Occurrences[j] : 0u);
#endif /* defined(AOSAR_DEM_OCCURRENCE) */
            if (Dem_Key(offset, j) != key) {
                Dem_Write(slot, 2u, key);
                Dem_Dirty = TRUE;
            }
        }
    }
#endif /* defined(AOSAR_DEM_NVM_ENTRY_COUNT) */
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_PutByte(DEM_CYCLE_OFFSET + (2u * i) + 1u,
                    Dem_Qualified[i] ? 1u : 0u);
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_EncodeEvent(i);
    }
#ifdef AOSAR_DEM_DTC_AGING_COUNT
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_AGING_COUNT); ++i) {
        Dem_EncodeAge(i);
    }
#endif /* defined(AOSAR_DEM_DTC_AGING_COUNT) */
#if defined(DEM_HAS_IMMEDIATE) && !defined(AOSAR_DEM_NVM_ENTRY_COUNT)
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_PutByte(DEM_FIRST_OFFSET + i, Dem_Occurred[i] ? 1u : 0u);
    }
#endif /* First-occurrence flags in DMC v3 through v5 */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    return Dem_Commit();
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

#endif /* defined(DEM_HAS_STORAGE) */

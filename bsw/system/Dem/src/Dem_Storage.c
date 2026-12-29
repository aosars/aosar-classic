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
/* DMC v2 and v3 put qualifications first, then event history in ID order.
 * A separate flag per immediate DTC follows in v3. */
#define DEM_CYCLE_OFFSET (14u + (4u * (AOSAR_DEM_NVM_COUNT)))
#define DEM_EVENT_OFFSET (DEM_CYCLE_OFFSET + (2u * (AOSAR_DEM_CYCLE_COUNT)))
#ifdef DEM_HAS_IMMEDIATE
#define DEM_FIRST_OFFSET (DEM_EVENT_OFFSET + (5u * (AOSAR_DEM_EVENT_COUNT)))
#endif /* defined(DEM_HAS_IMMEDIATE) */

/* External indicator requests must be reasserted after initialization
 * (SWS_Dem_00833, SWS_Dem_00834). Only the native state owner interprets
 * this bit, and only after the complete image passes its CRC check. */
static uint8 Dem_StoredBits(uint8 bits)
{
    return bits & (0xffu ^ DEM_UDS_STATUS_WIR);
}

static boolean Dem_ValidHistory(uint32 index)
{
    const uint32 offset = DEM_EVENT_OFFSET + (5u * index);
    const Aosar_DemEventCycleType *rule = &Aosar_DemEventCycles[index];
    const uint8 bits = Dem_StoredBits(NvM_Block.Ram[offset + 2u]);
    const uint8 previous = NvM_Block.Ram[offset + 3u];
    const uint8 threshold = NvM_Block.Ram[offset + 4u];
    if ((Dem_Read(offset, 2u) != rule->EventId) || (threshold == 0u) ||
        (!rule->Adaptable && (threshold != rule->ConfirmationThreshold))) {
        return FALSE;
    }
    if ((bits & DEM_UDS_STATUS_TFSLC) == 0u) {
        return (previous == 0u) && ((bits == DEM_INITIAL_UDS) || (bits == 0u) ||
                                    (bits == DEM_UDS_STATUS_TNCTOC));
    }
    const boolean current = (bits & DEM_UDS_STATUS_TFTOC) != 0u;
    const boolean failed = (bits & DEM_UDS_STATUS_TF) != 0u;
    const boolean pending = (bits & DEM_UDS_STATUS_PDTC) != 0u;
    const boolean untested = (bits & DEM_UDS_STATUS_TNCTOC) != 0u;
    if (((bits & DEM_UDS_STATUS_TNCSLC) != 0u) ||
        (current && (untested || (!failed && !rule->Recoverable))) ||
        (failed && !current && !untested) ||
        ((current || failed) && !pending)) {
        return FALSE;
    }
    if ((bits & DEM_UDS_STATUS_CDTC) != 0u) {
        return previous == 0u;
    }
    const uint32 trips = (uint32)previous + (current ? 1u : 0u);
    return (trips < threshold) && (pending == (trips != 0u));
}

#ifdef DEM_HAS_IMMEDIATE
static boolean Dem_ValidOccurrence(uint32 index)
{
    const uint32 dtc = Aosar_DemImmediateDtcs[index];
    const uint8 flag = NvM_Block.Ram[DEM_FIRST_OFFSET + index];
    const Aosar_DemStorageTriggerType trigger =
        Aosar_DemMemories[Dem_MemoryOf(dtc)].Trigger;
    const uint8 mask = (trigger == AOSAR_DEM_TRIGGER_ON_CONFIRMED)
                           ? DEM_UDS_STATUS_CDTC
                           : DEM_UDS_STATUS_TFSLC;
    uint8 bits = 0u;
    for (uint32 j = 0u; j < (AOSAR_DEM_EVENT_DTC_COUNT); ++j) {
        const Aosar_DemEventDtcType *link = &Aosar_DemEventDtcs[j];
        if (link->DtcIndex == dtc) {
            bits |= NvM_Block.Ram[DEM_EVENT_OFFSET +
                                  (5u * (uint32)link->EventIndex) + 2u];
        }
    }
    /* Only an FDC threshold can trigger storage before a failure. */
    return ((bits & mask) != 0u)
               ? (flag == 1u)
               : ((flag == 0u) ||
                  ((flag == 1u) &&
                   (trigger == AOSAR_DEM_TRIGGER_ON_FDC_THRESHOLD)));
}
#endif /* defined(DEM_HAS_IMMEDIATE) */

static boolean Dem_ValidState(void)
{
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
    }
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        if (!Dem_ValidOccurrence(i)) {
            return FALSE;
        }
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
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

#if !defined(AOSAR_DEM_NVM_STATE_VERSION) || defined(AOSAR_NATIVE_DEM_STATUS)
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
        const uint32 offset = DEM_EVENT_OFFSET + (5u * i);
        Dem_Write(offset, 2u, Aosar_DemEvents[i].EventId);
        NvM_Block.Ram[offset + 2u] = DEM_INITIAL_UDS;
        NvM_Block.Ram[offset + 4u] =
            Aosar_DemEventCycles[i].ConfirmationThreshold;
    }
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
}
#endif /* Counter-only image or native status owner */

boolean Dem_Restore(void)
{
    if (NvM_ReadBlock(NvM_Block.Id, NULL_PTR) != E_OK) {
        return FALSE;
    }
    Dem_Dirty = !Dem_Completed() || !Dem_ValidImage();
    if (Dem_Dirty) {
#if defined(AOSAR_DEM_NVM_STATE_VERSION) && !defined(AOSAR_NATIVE_DEM_STATUS)
        /* The external owner must recover its own state. */
        return FALSE;
#else
        Dem_DefaultImage();
#endif /* Externally owned shared image */
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        Dem_Counters[Aosar_DemNvMSlots[i].EventIndex] = Dem_Decode(i);
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_Qualified[i] =
            NvM_Block.Ram[DEM_CYCLE_OFFSET + (2u * i) + 1u] != 0u;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        const uint32 offset = DEM_EVENT_OFFSET + (5u * i);
        Dem_History[i].Bits = Dem_StoredBits(NvM_Block.Ram[offset + 2u]);
        Dem_History[i].Previous = NvM_Block.Ram[offset + 3u];
        Dem_History[i].Threshold = NvM_Block.Ram[offset + 4u];
    }
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_Occurred[i] = NvM_Block.Ram[DEM_FIRST_OFFSET + i] != 0u;
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    return TRUE;
}

static boolean Dem_Available(void)
{
    NvM_RequestResultType result;
    return (NvM_GetErrorStatus(NvM_Block.Id, &result) == E_OK) &&
           (result != NVM_REQ_PENDING);
}

static boolean Dem_Commit(void)
{
    if (Dem_Dirty) {
        Dem_Write(DEM_CRC_OFFSET, 4u, Dem_Checksum());
        if ((NvM_WriteBlock(NvM_Block.Id, NULL_PTR) != E_OK) ||
            !Dem_Completed()) {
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

static void Dem_EncodeEvent(uint32 index)
{
    const uint32 offset = DEM_EVENT_OFFSET + (5u * index);
    Dem_PutByte(offset + 2u, Dem_StoredBits(Dem_History[index].Bits));
    Dem_PutByte(offset + 3u, Dem_History[index].Previous);
    Dem_PutByte(offset + 4u, Dem_History[index].Threshold);
}
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

#ifdef DEM_HAS_IMMEDIATE
/* Start from the last committed image. Neither an unrelated live change
 * nor a previously failed immediate write may leak into this DTC. */
void Dem_StoreFirst(uint32 index)
{
    if (!Dem_Available()) {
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
    /* Clearing and retriggering can reproduce exactly the prior bytes. */
    Dem_Dirty = TRUE;
    Dem_PutByte(DEM_FIRST_OFFSET + index, 1u);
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
    if (!Dem_Available()) {
        return FALSE;
    }
#ifdef DEM_HAS_COUNTER_SLOTS
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        Dem_Encode(i);
    }
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */
#ifdef AOSAR_NATIVE_DEM_STATUS
    for (uint32 i = 0u; i < (AOSAR_DEM_CYCLE_COUNT); ++i) {
        Dem_PutByte(DEM_CYCLE_OFFSET + (2u * i) + 1u,
                    Dem_Qualified[i] ? 1u : 0u);
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_EVENT_COUNT); ++i) {
        Dem_EncodeEvent(i);
    }
#ifdef DEM_HAS_IMMEDIATE
    for (uint32 i = 0u; i < (AOSAR_DEM_DTC_IMMEDIATE_COUNT); ++i) {
        Dem_PutByte(DEM_FIRST_OFFSET + i, Dem_Occurred[i] ? 1u : 0u);
    }
#endif /* defined(DEM_HAS_IMMEDIATE) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */
    return Dem_Commit();
}

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

#endif /* defined(DEM_HAS_STORAGE) */

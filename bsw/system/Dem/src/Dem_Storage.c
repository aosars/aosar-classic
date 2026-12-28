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
 * @brief Little-endian DMC counter records in permanent NvM RAM.
 */

#include "Dem_Storage.h"
#include "Aosar_DemNvM_Cfg.h"
#include "Dem_Cfg.h"
#include "NvM.h"
#include "SchM_NvM.h"
#include "Std_Types.h"

/* A shared image without counters has a different owner. */
#if (AOSAR_DEM_NVM_COUNT) > 0u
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

/* Set on repair or an actual counter change. Clear only after commit. */
static boolean Dem_Dirty;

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

static sint16 Dem_Decode(uint32 slot)
{
    const sint32 raw =
        (sint32)Dem_Read(DEM_HEADER_BYTES + (4u * slot) + 2u, 2u);
    return (sint16)((raw >= 32768) ? (raw - 65536) : raw);
}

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
    return TRUE;
}

boolean Dem_RestoreCounters(sint16 *counters)
{
    if (NvM_ReadBlock(NvM_Block.Id, NULL_PTR) != E_OK) {
        return FALSE;
    }
    Dem_Dirty = !Dem_Completed() || !Dem_ValidImage();
    if (Dem_Dirty) {
#ifdef AOSAR_DEM_NVM_STATE_VERSION
        /* Other owners must provision or recover their part of the image. */
        return FALSE;
#else
        for (uint32 i = 0u; i < (AOSAR_DEM_NVM_BYTES); ++i) {
            NvM_Block.Ram[i] = 0u;
        }
        Dem_Write(0u, 3u, 0x434d44u);
        NvM_Block.Ram[3] = DEM_IMAGE_VERSION;
        Dem_Write(4u, 4u, AOSAR_DEM_NVM_CONFIG);
        Dem_Write(8u, 2u, AOSAR_DEM_NVM_COUNT);
        for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
            Dem_Write(DEM_HEADER_BYTES + (4u * i), 2u,
                      Aosar_DemNvMSlots[i].EventId);
        }
#endif /* defined(AOSAR_DEM_NVM_STATE_VERSION) */
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        counters[Aosar_DemNvMSlots[i].EventIndex] = Dem_Decode(i);
    }
    return TRUE;
}

boolean Dem_SaveCounters(const sint16 *counters)
{
    NvM_RequestResultType result;
    if ((NvM_GetErrorStatus(NvM_Block.Id, &result) != E_OK) ||
        (result == NVM_REQ_PENDING)) {
        return FALSE;
    }
    for (uint32 i = 0u; i < (AOSAR_DEM_NVM_COUNT); ++i) {
        const sint32 value = counters[Aosar_DemNvMSlots[i].EventIndex];
        if (value != Dem_Decode(i)) {
            const sint32 raw = (value < 0) ? (value + 65536) : value;
            Dem_Write(DEM_HEADER_BYTES + (4u * i) + 2u, 2u, (uint32)raw);
            Dem_Dirty = TRUE;
        }
    }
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

#define DEM_STOP_SEC_CODE
#include "Dem_MemMap.h"

#endif /* (AOSAR_DEM_NVM_COUNT) > 0u */

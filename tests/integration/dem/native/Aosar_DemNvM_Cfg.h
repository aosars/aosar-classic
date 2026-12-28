/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemNvM_Cfg.h
 * @brief Three stored counters in a padded block.
 */

#ifndef AOSAR_DEMNVM_CFG_H
#define AOSAR_DEMNVM_CFG_H

#include "Std_Types.h"

#define AOSAR_DEM_NVM_ID     42u
#define AOSAR_DEM_NVM_BYTES  32u
#define AOSAR_DEM_NVM_RECORD 26u
#define AOSAR_DEM_NVM_CONFIG 0x12345678u
#define AOSAR_DEM_NVM_COUNT  3u

typedef struct
{
    uint16 EventId;    /**< Sparse event key. */
    uint16 EventIndex; /**< Zero-based event table offset. */
} Aosar_DemNvMSlotType;

#if (AOSAR_DEM_NVM_COUNT) > 0u
extern const Aosar_DemNvMSlotType Aosar_DemNvMSlots[AOSAR_DEM_NVM_COUNT];
#endif /* (AOSAR_DEM_NVM_COUNT) > 0u */

#endif /* AOSAR_DEMNVM_CFG_H */

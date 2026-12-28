/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemNvM_Cfg.c
 * @brief Persistent slots in event order.
 */

#include "Aosar_DemNvM_Cfg.h"

#if (AOSAR_DEM_NVM_COUNT) > 0u
const Aosar_DemNvMSlotType Aosar_DemNvMSlots[AOSAR_DEM_NVM_COUNT] = {
    { 1u, 0u }, { 2u, 1u }, { 21u, 4u }
};
#endif /* (AOSAR_DEM_NVM_COUNT) > 0u */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemCycle_Cfg.h
 * @brief Cycle rules for standard reports and monitor-internal events.
 */

#ifndef AOSAR_DEMCYCLE_CFG_H
#define AOSAR_DEMCYCLE_CFG_H

#include "Dem_Cfg.h"

#define AOSAR_DEM_CYCLE_COUNT      3u
#define AOSAR_DEM_CYCLE_HAS_DTCS   STD_ON
#define AOSAR_DEM_CYCLE_NVM_CONFIG 0x12345678u

typedef struct
{
    uint8 Id;           /**< Sparse operation cycle key. */
    boolean Dependent;  /**< Restart with the leader only if qualified. */
    uint8 LeadingIndex; /**< Parent index or zero if independent. */
} Aosar_DemOperationCycleType;

typedef struct
{
    uint16 EventId;   /**< Same key as the corresponding event row. */
    uint8 CycleIndex; /**< Zero-based cycle index. */
    uint8 ConfirmationThreshold; /**< Failed trips needed, 1 through 255. */
    boolean Adaptable;           /**< Allow runtime threshold changes. */
    boolean Recoverable;         /**< Accept a pass in the failing cycle. */
} Aosar_DemEventCycleType;

extern const uint32 Aosar_DemCycleLayoutId;
extern const Aosar_DemOperationCycleType Aosar_DemCycles[AOSAR_DEM_CYCLE_COUNT];
extern const Aosar_DemEventCycleType
    Aosar_DemEventCycles[AOSAR_DEM_EVENT_COUNT];

#endif /* AOSAR_DEMCYCLE_CFG_H */

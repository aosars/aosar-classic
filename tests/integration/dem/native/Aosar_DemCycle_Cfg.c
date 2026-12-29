/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_DemCycle_Cfg.c
 * @brief The highest cycle ID is a dependent child of ignition.
 */

#include "Aosar_DemCycle_Cfg.h"

const uint32 Aosar_DemCycleLayoutId = AOSAR_DEM_CYCLE_NVM_CONFIG;
const Aosar_DemOperationCycleType Aosar_DemCycles[AOSAR_DEM_CYCLE_COUNT] = {
    { 0u, FALSE, 0u }, { 7u, FALSE, 0u }, { 255u, TRUE, 0u }
};
const Aosar_DemEventCycleType Aosar_DemEventCycles[AOSAR_DEM_EVENT_COUNT] = {
    { 1u, 0u, 2u, TRUE, TRUE },     { 2u, 0u, 1u, FALSE, FALSE },
    { 11u, 1u, 1u, FALSE, TRUE },   { 13u, 2u, 3u, FALSE, TRUE },
    { 21u, 1u, 255u, FALSE, TRUE }, { 65534u, 1u, 1u, FALSE, TRUE },
    { 65535u, 2u, 1u, FALSE, TRUE }
};

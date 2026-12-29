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
 * @file Dem.h
 * @brief Serial event qualification and counter persistence.
 */

#ifndef DEM_H
#define DEM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

/** @brief Diagnostic Event Manager module identifier. */
#define DEM_MODULE_ID 54u

/** @brief Development errors.
 * @see SWS_Dem_00173
 */
#define DEM_E_WRONG_CONFIGURATION 0x10u
#define DEM_E_PARAM_POINTER       0x11u
#define DEM_E_PARAM_DATA          0x12u
#define DEM_E_INIT_FAILED         0x14u
#define DEM_E_UNINIT              0x20u
#define DEM_E_WRONG_CONDITION     0x40u

/** @brief No monitor-supplied fault detection counter is bound. */
#define DEM_E_NO_FDC_AVAILABLE 2u

/** @brief Reserved for a future selectable configuration. */
typedef struct Dem_Config Dem_ConfigType;

/**
 * @brief Start volatile monitoring and clear debounce progress.
 * @note Serialize all Dem and NvM calls. Retry a failed shutdown first.
 * @see SWS_Dem_00179
 */
void Dem_PreInit(void);

/**
 * @brief Restore stored counters and retain early volatile qualifications.
 * @param[in] ConfigPtr NULL_PTR selects the precompiled ECU.
 * @note Initialize NvM first if the ECU binds a counter block.
 * @see SWS_Dem_00181
 */
void Dem_Init(const Dem_ConfigType *ConfigPtr);

/**
 * @brief Save changed counters. Repeat after a failed write to retry.
 * @see SWS_Dem_00182
 */
void Dem_Shutdown(void);

/**
 * @brief Submit a standard monitor result for immediate processing.
 * @param[in] EventId Configured event key.
 * @param[in] EventStatus PASSED, FAILED or a supported preliminary result.
 * @retval E_OK The report was accepted.
 * @retval E_NOT_OK Invalid event, result or lifecycle phase.
 * @see SWS_Dem_00183
 */
Std_ReturnType Dem_SetEventStatus(Dem_EventIdType EventId,
                                  Dem_EventStatusType EventStatus);

/**
 * @brief Read the last qualified monitor status.
 * @param[in] EventID Configured event key.
 * @param[out] MonitorStatus Non-null destination, unchanged on failure.
 * @retval E_OK The monitor status was written.
 * @retval E_NOT_OK Invalid key, destination or lifecycle phase.
 * @see SWS_Dem_91007
 */
Std_ReturnType Dem_GetMonitorStatus(Dem_EventIdType EventID,
                                    Dem_MonitorStatusType *MonitorStatus);

/**
 * @brief Read the signed fault detection counter in the range -128 to 127.
 * @param[in] EventId Configured event key.
 * @param[out] FaultDetectionCounter Non-null destination, unchanged on error.
 * @retval E_OK The scaled counter was written.
 * @retval DEM_E_NO_FDC_AVAILABLE Monitor-internal event without an FDC.
 * @retval E_NOT_OK Invalid key, destination or lifecycle phase.
 * @see SWS_Dem_00203
 */
Std_ReturnType Dem_GetFaultDetectionCounter(Dem_EventIdType EventId,
                                            sint8 *FaultDetectionCounter);

/**
 * @brief Control debounce progress without changing the monitor result.
 * @param[in] EventId Configured event key.
 * @param[in] DebounceResetStatus Freeze or reset command.
 * @retval E_OK The command was accepted.
 * @retval E_NOT_OK Invalid key, command or lifecycle phase.
 * @see SWS_Dem_00683
 */
Std_ReturnType
Dem_ResetEventDebounceStatus(Dem_EventIdType EventId,
                             Dem_DebounceResetStatusType DebounceResetStatus);

#endif /* DEM_H */

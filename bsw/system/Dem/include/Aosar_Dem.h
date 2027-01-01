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
 * @file Aosar_Dem.h
 * @brief Host cycle, snapshot and aging services.
 */

#ifndef AOSAR_DEM_H
#define AOSAR_DEM_H

#include "Std_Types.h"
#include "Rte_Dem_Type.h"
#ifdef AOSAR_NATIVE_DEM_DTC
#include <Aosar_DemDtc_Cfg.h>
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */

#ifdef AOSAR_NATIVE_DEM_STATUS
/**
 * @brief Queue an untested event's UDS failure reset without reporting a pass.
 * @param[in] EventId Configured event key.
 * @retval E_OK Reset accepted for scheduled processing.
 * @retval E_NOT_OK Invalid phase or key, or already tested this cycle.
 * @note Host substitute for the RTE operation. The monitor is unchanged.
 * @see SWS_Dem_00185, SWS_Dem_00331, SWS_Dem_00187, SWS_Dem_00638
 */
Std_ReturnType Dem_ResetEventStatus(Dem_EventIdType EventId);

/**
 * @brief Request one restart after PreInit, processed after Init.
 * @param[in] OperationCycleId Configured cycle ID, independent of table order.
 * @retval E_OK Accepted for the next scheduled update.
 * @retval E_NOT_OK Invalid phase, unknown cycle or restart already pending.
 * @see SWS_Dem_00194
 */
Std_ReturnType Dem_RestartOperationCycle(uint8 OperationCycleId);

#ifdef AOSAR_NATIVE_DEM_DTC
#ifdef AOSAR_DEM_PRESTORE_EVENT_COUNT
/**
 * @brief Sample one event synchronously into the RAM pool.
 * @param[in] EventId Enabled event, independent of its combined DTC.
 * @retval E_OK Created or replaced the event's candidate.
 * @retval E_NOT_OK Invalid phase or event, disabled or pool full.
 * @note Host substitute for the RTE operation. Serialize with Dem processing.
 * @note Only events selected for NvM retain unused samples at shutdown.
 * @see SWS_Dem_00188, SWS_Dem_00808, SWS_Dem_01320
 */
Std_ReturnType Dem_PrestoreFreezeFrame(Dem_EventIdType EventId);

/**
 * @brief Release only the candidate, leaving stored records intact.
 * @param[in] EventId Owner of the candidate.
 * @retval E_OK Released the candidate.
 * @retval E_NOT_OK Invalid phase or event, or no candidate.
 * @see SWS_Dem_00193, SWS_Dem_00050
 */
Std_ReturnType Dem_ClearPrestoredFreezeFrame(Dem_EventIdType EventId);
#endif /* defined(AOSAR_DEM_PRESTORE_EVENT_COUNT) */

/** @brief Host view of the selected DTC's aging data elements. */
typedef struct
{
    boolean Stored; /**< Entry allocated, including without aging. */
    uint8 Up;       /**< Completed cycles, zero when aging is disabled. */
    uint8 Down;     /**< Remaining cycles, 255 when aging is disabled. */
} Aosar_DemAgingStatusType;

/**
 * @brief Read the DTC selected by client zero without changing the selection.
 * @param[out] Status Non-null destination, unchanged on failure.
 * @retval E_OK A single mapped DTC was selected and its counters returned.
 * @retval E_NOT_OK Null pointer, pending clear or no readable selection.
 * @note Serialize with the main function and DTC selection. DET can stop
 *       the host on an invalid phase or a missing selection.
 * @see SWS_Dem_00643, SWS_Dem_00673, SWS_Dem_01043, SWS_Dem_01044
 */
Std_ReturnType Aosar_Dem_GetAging(Aosar_DemAgingStatusType *Status);
#endif /* defined(AOSAR_NATIVE_DEM_DTC) */
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

#endif /* AOSAR_DEM_H */

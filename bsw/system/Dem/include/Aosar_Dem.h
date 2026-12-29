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
 * @brief Host cycle request and read-only aging counters.
 */

#ifndef AOSAR_DEM_H
#define AOSAR_DEM_H

#include "Std_Types.h"

#ifdef AOSAR_NATIVE_DEM_STATUS
/**
 * @brief Request one restart after PreInit, processed after Init.
 * @param[in] OperationCycleId Configured cycle ID, independent of table order.
 * @retval E_OK Accepted for the next scheduled update.
 * @retval E_NOT_OK Invalid phase, unknown cycle or restart already pending.
 * @see SWS_Dem_00194
 */
Std_ReturnType Dem_RestartOperationCycle(uint8 OperationCycleId);

#ifdef AOSAR_NATIVE_DEM_DTC
/** @brief Host view of the selected DTC's aging data elements. */
typedef struct
{
    boolean Stored; /**< Active aging entry, including one awaiting a pass. */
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

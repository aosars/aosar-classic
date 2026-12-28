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
 * @file Rte_Dem_Type.h
 * @brief Event and debounce types shared by Dem clients.
 */

#ifndef RTE_DEM_TYPE_H
#define RTE_DEM_TYPE_H

#include "Std_Types.h"

/** @brief Nonzero event key in the ECU event table.
 * @see SWS_Dem_00925
 */
typedef uint16 Dem_EventIdType;

/** @brief Qualified and preliminary monitor reports.
 * @see SWS_Dem_00926
 */
typedef uint8 Dem_EventStatusType;
#define DEM_EVENT_STATUS_PASSED                0u
#define DEM_EVENT_STATUS_FAILED                1u
#define DEM_EVENT_STATUS_PREPASSED             2u
#define DEM_EVENT_STATUS_PREFAILED             3u
#define DEM_EVENT_STATUS_FDC_THRESHOLD_REACHED 4u

/** @brief Monitor status bits for the current operating interval.
 * @see SWS_Dem_91005
 */
typedef uint8 Dem_MonitorStatusType;
#define DEM_MONITOR_STATUS_TF     0x01u
#define DEM_MONITOR_STATUS_TNCTOC 0x02u

/** @brief Freeze an active timer or discard debounce progress.
 * @see SWS_Dem_00927
 */
typedef uint8 Dem_DebounceResetStatusType;
#define DEM_DEBOUNCE_STATUS_FREEZE 0u
#define DEM_DEBOUNCE_STATUS_RESET  1u

#endif /* RTE_DEM_TYPE_H */

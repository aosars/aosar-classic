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

/** @brief One unsigned monitor word supplied with an event report.
 * @see SWS_Dem_91036
 */
typedef uint32 Dem_MonitorDataType;

/** @brief Reason for reinitializing a diagnostic monitor.
 * @see SWS_Dem_00942
 */
typedef uint8 Dem_InitMonitorReasonType;
#define DEM_INIT_MONITOR_CLEAR              0x01u
#define DEM_INIT_MONITOR_RESTART            0x02u
#define DEM_INIT_MONITOR_REENABLED          0x03u
#define DEM_INIT_MONITOR_STORAGE_REENABLED  0x04u

/** @brief Monitor status bits for the current operating interval.
 * @see SWS_Dem_91005
 */
typedef uint8 Dem_MonitorStatusType;
#define DEM_MONITOR_STATUS_TF     0x01u
#define DEM_MONITOR_STATUS_TNCTOC 0x02u

/** @brief Debounce state bits for a Dem-managed event (SWS_Dem_01000). */
typedef uint8 Dem_DebouncingStateType;
#define DEM_TEMPORARILY_DEFECTIVE 0x01u
#define DEM_FINALLY_DEFECTIVE     0x02u
#define DEM_TEMPORARILY_HEALED    0x04u
#define DEM_TEST_COMPLETE         0x08u
#define DEM_DTR_UPDATE            0x10u

/** @brief Freeze an active timer or discard debounce progress.
 * @see SWS_Dem_00927
 */
typedef uint8 Dem_DebounceResetStatusType;
#define DEM_DEBOUNCE_STATUS_FREEZE 0u
#define DEM_DEBOUNCE_STATUS_RESET  1u

/** @brief Indicator modes in service encoding.
 * @see SWS_Dem_00930
 */
typedef uint8 Dem_IndicatorStatusType;
#define DEM_INDICATOR_OFF        0x00u
#define DEM_INDICATOR_CONTINUOUS 0x01u
#define DEM_INDICATOR_BLINKING   0x02u
#define DEM_INDICATOR_BLINK_CONT 0x03u
#define DEM_INDICATOR_SLOW_FLASH 0x04u
#define DEM_INDICATOR_FAST_FLASH 0x05u
#define DEM_INDICATOR_ON_DEMAND  0x06u
#define DEM_INDICATOR_SHORT      0x07u

/** @brief ISO 14229 event and DTC flags (SWS_Dem_00928). */
typedef uint8 Dem_UdsStatusByteType;
#define DEM_UDS_STATUS_TF     0x01u
#define DEM_UDS_STATUS_TFTOC  0x02u
#define DEM_UDS_STATUS_PDTC   0x04u
#define DEM_UDS_STATUS_CDTC   0x08u
#define DEM_UDS_STATUS_TNCSLC 0x10u
#define DEM_UDS_STATUS_TFSLC  0x20u
#define DEM_UDS_STATUS_TNCTOC 0x40u
#define DEM_UDS_STATUS_WIR    0x80u

/** @brief Three-byte UDS code format (SWS_Dem_00933). */
typedef uint8 Dem_DTCFormatType;
#define DEM_DTC_FORMAT_UDS 1u

/** @brief Primary or 0x0100 plus the configured user ID (SWS_Dem_00934). */
typedef uint16 Dem_DTCOriginType;
#define DEM_DTC_ORIGIN_PRIMARY_MEMORY 0x0001u

#endif /* RTE_DEM_TYPE_H */

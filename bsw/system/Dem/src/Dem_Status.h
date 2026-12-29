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
 * @file Dem_Status.h
 * @brief Internal contract between qualification, deferred status and storage.
 */

#ifndef DEM_STATUS_H
#define DEM_STATUS_H

#include "Dem.h"
#include "Dem_Config.h"
#include "Std_Types.h"

/** @brief Uncompleted since clear and in this cycle (SWS_Dem_00385). */
#define DEM_INITIAL_UDS 0x50u

/** @brief Five-byte DMC event rows encode the ID separately from history. */
typedef struct
{
    Dem_UdsStatusByteType
        Bits;        /**< Raw status before applying the memory mask. */
    uint8 Previous;  /**< Completed failed cycles. Excludes the active cycle. */
    uint8 Threshold; /**< Confirmation limit, 1 through 255. */
} Dem_HistoryType;

#ifdef AOSAR_NATIVE_DEM_NVM
/* Owned by Dem_Status. Only startup and shutdown may transfer full history. */
extern Dem_HistoryType Dem_History[AOSAR_DEM_EVENT_COUNT];
extern boolean Dem_Qualified[AOSAR_DEM_CYCLE_COUNT];
#ifdef DEM_HAS_IMMEDIATE
extern boolean Dem_Occurred[AOSAR_DEM_DTC_IMMEDIATE_COUNT];
#endif /* defined(DEM_HAS_IMMEDIATE) */
#endif /* defined(AOSAR_NATIVE_DEM_NVM) */

/** @brief Start with default UDS state and no deferred work. */
void Dem_StatusPreInit(void);

/**
 * @brief Recover monitor state unless an early report takes precedence.
 * @param[in] index Valid event table index.
 * @return Synchronous status to publish after Init.
 */
Dem_MonitorStatusType Dem_InitialMonitor(uint32 index);

/** @brief Finish reports before a queued restart or clear. */
void Dem_ProcessStatus(void);

/**
 * @brief Fold a qualified report into the active cycle.
 * @param[in] index Valid event table index.
 * @param[in] failed TRUE on a failed result.
 * @retval TRUE The monitor is failed, including a suppressed recovery.
 * @retval FALSE The monitor has passed.
 */
boolean Dem_Record(uint32 index, boolean failed);

#ifdef DEM_HAS_IMMEDIATE
/**
 * @brief Latch a storage threshold crossing until scheduled processing.
 * @param[in] index Valid event table index.
 */
void Dem_FdcReached(uint32 index);
#endif /* defined(DEM_HAS_IMMEDIATE) */

/**
 * @brief Reset debounce progress and set the monitor after a cycle or clear.
 * @param[in] index Valid event table index.
 * @param[in] status New synchronous status.
 */
void Dem_ResetMonitor(uint32 index, Dem_MonitorStatusType status);

/**
 * @brief Report a development error when enabled.
 * @param[in] api Service ID.
 * @param[in] error Development error code.
 */
void Dem_Error(uint8 api, uint8 error);

/**
 * @brief Check access before reading or accepting deferred work.
 * @param[in] api Service ID.
 * @param[in] early TRUE permits calls after PreInit.
 * @retval TRUE The operation is permitted.
 * @retval FALSE Uninitialized or frozen for storage retry.
 */
boolean Dem_Ready(uint8 api, boolean early);

#endif /* DEM_STATUS_H */

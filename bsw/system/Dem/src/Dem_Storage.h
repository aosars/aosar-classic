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
 * @file Dem_Storage.h
 * @brief Serialized recovery and storage of Dem counters and status.
 */

#ifndef DEM_STORAGE_H
#define DEM_STORAGE_H

#include "Dem_Config.h"
#include "Std_Types.h"

#ifdef DEM_HAS_COUNTER_SLOTS
/** @brief Event counters owned by Dem.c, frozen while saving. */
extern sint16 Dem_Counters[AOSAR_DEM_EVENT_COUNT];
#endif /* defined(DEM_HAS_COUNTER_SLOTS) */

#ifdef DEM_OWNS_BLOCK
/**
 * @brief Queue a fresh image without reading the previous block.
 * @retval TRUE The permanent buffer holds the pending write.
 * @retval FALSE NvM is unavailable or the buffer is busy.
 */
boolean Dem_StartInitialization(void);

/**
 * @brief Check one queued initialization before allowing further writes.
 * @param[in] finish TRUE to run the serial backend before checking.
 * @retval DEM_PENDING Still queued.
 * @retval E_OK Defaults committed.
 * @retval E_NOT_OK Write failed. Later writes still start from defaults.
 */
Std_ReturnType Dem_CheckInitialization(boolean finish);
#endif /* defined(DEM_OWNS_BLOCK) */

#ifdef DEM_HAS_IMMEDIATE
/**
 * @brief Persist one DTC from the scheduled context.
 * @param[in] index Valid index in the immediate DTC list.
 * @param[in] victim Displaced DTC index or the DTC count if none.
 * @note Failure restores the previous RAM image for the next DTC.
 */
void Dem_StoreFirst(uint32 index, uint32 victim);
#endif /* defined(DEM_HAS_IMMEDIATE) */

/**
 * @brief Validate the whole record before restoring counters or status.
 * @retval TRUE The restored or default image is ready.
 * @retval FALSE The block could not be accessed or needs external recovery.
 */
boolean Dem_Restore(void);

/**
 * @brief Commit changes and retain the pending image on write failure.
 * @retval TRUE Saved or unchanged.
 * @retval FALSE Retry required.
 */
boolean Dem_Save(void);

#endif /* DEM_STORAGE_H */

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
 * @brief Serialized startup and shutdown of the selected event counters.
 */

#ifndef DEM_STORAGE_H
#define DEM_STORAGE_H

#include "Std_Types.h"

/**
 * @brief Validate the complete record before restoring the first counter.
 * @param[out] counters Non-null event array, cleared during PreInit.
 * @retval TRUE Restored or default counters are available.
 * @retval FALSE The block could not be accessed or needs external recovery.
 */
boolean Dem_RestoreCounters(sint16 *counters);

/**
 * @brief Commit changes and retain the pending image on write failure.
 * @param[in] counters Non-null frozen event array.
 * @retval TRUE Saved or unchanged.
 * @retval FALSE Retry required.
 */
boolean Dem_SaveCounters(const sint16 *counters);

#endif /* DEM_STORAGE_H */

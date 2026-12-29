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
 * @file SchM_Dem.h
 * @brief Dem scheduled service.
 */

#ifndef SCHM_DEM_H
#define SCHM_DEM_H

/**
 * @brief Advance debounce timers and process deferred status changes.
 * @note Serialize with the module services.
 * @see SWS_Dem_00266
 */
void Dem_MainFunction(void);

#endif /* SCHM_DEM_H */

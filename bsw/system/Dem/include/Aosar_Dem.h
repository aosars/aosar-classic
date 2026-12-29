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
 * @brief Host binding for the RTE operation cycle request.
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
#endif /* defined(AOSAR_NATIVE_DEM_STATUS) */

#endif /* AOSAR_DEM_H */

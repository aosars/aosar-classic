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
 * @file Dem_Dcm.h
 * @brief Diagnostic client services for the serial UDS profile.
 */

#ifndef DEM_DCM_H
#define DEM_DCM_H

#include "Dem.h" /* IWYU pragma: export */
#include "Rte_Dem_Type.h"
#include "Std_Types.h"

#if defined(AOSAR_NATIVE_DEM_STATUS) && defined(AOSAR_NATIVE_DEM_DTC)
/**
 * @brief Filter primary DTCs by configured extended data record number.
 * @param[in] ClientId Client 0.
 * @param[in] DTCFormat DEM_DTC_FORMAT_UDS.
 * @param[in] ExtendedDataRecordNumber Exact number from 0x01 through 0xFD.
 * @retval E_OK Filter set, possibly with no matching DTCs.
 * @retval E_NOT_OK Invalid client, state, format or number.
 * @note Use Dem_GetNumberOfFilteredDTC and Dem_GetNextFilteredDTC.
 * @see SWS_Dem_91192, SWS_Dem_01362, SWS_Dem_01378
 */
Std_ReturnType Dem_SetDTCFilterByExtendedDataRecordNumber(
    uint8 ClientId, Dem_DTCFormatType DTCFormat,
    uint8 ExtendedDataRecordNumber);
#endif /* Native DTC services */

#endif /* DEM_DCM_H */

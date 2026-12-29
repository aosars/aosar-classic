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
 * @file Aosar_DemNvM.h
 * @brief Exact-size backend contract for the configured Dem image.
 */

#ifndef AOSAR_DEMNVM_H
#define AOSAR_DEMNVM_H

#include "Std_Types.h"

/**
 * @brief Read a complete block synchronously.
 * @param[in] id Selected block handle.
 * @param[out] data Non-null destination for length bytes.
 * @param[in] length Configured block size in bytes.
 * @retval E_OK The complete block was read.
 * @retval E_NOT_OK Read failure or length mismatch.
 */
Std_ReturnType Aosar_DemNvM_ReadBlock(uint16 id, uint8 *data, uint16 length);

/**
 * @brief Replace a complete block atomically.
 * @param[in] id Selected block handle.
 * @param[in] data Non-null source of length bytes.
 * @param[in] length Configured block size in bytes.
 * @retval E_OK The image was committed.
 * @retval E_NOT_OK The previous record is intact.
 */
Std_ReturnType Aosar_DemNvM_WriteBlock(uint16 id, const uint8 *data,
                                       uint16 length);

#endif /* AOSAR_DEMNVM_H */

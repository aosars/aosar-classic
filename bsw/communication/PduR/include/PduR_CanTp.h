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
 * @file PduR_CanTp.h
 * @brief Single-partition transport callbacks from CanTp.
 */
#ifndef PDUR_CANTP_H
#define PDUR_CANTP_H

#include "PduR_Com.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Forward a segment request to the mapped Com I-PDU.
 * @param[in] id Local TP callback handle.
 * @param[in] info Non-null borrowed descriptor with SduLength writable
 * bytes. A zero-byte request permits a null payload pointer.
 * @param[in] retry Borrowed acknowledgement or rewind, or NULL_PTR.
 * @param[out] availableDataPtr Non-null caller storage for remaining
 * bytes. Outputs change only on success. No pointers are retained.
 * @retval BUFREQ_OK Complete copy or query.
 * @retval BUFREQ_E_BUSY Com cannot supply the full request.
 * @retval BUFREQ_E_NOT_OK Invalid call or inactive transfer.
 * @note Synchronous and reentrant. DET stops on development errors.
 * @see SWS_PduR_00518
 */
BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr);

/**
 * @brief Pass the final TP result to the originating Com I-PDU.
 * @param[in] id Local TP callback handle.
 * @param[in] result E_OK on success, E_NOT_OK on failure.
 * @note Synchronous and reentrant. PduR rejects offline calls and invalid
 *       handles. Com validates the forwarded result without releasing the
 *       session on an invalid value. Each module uses its own DET switch.
 * @see SWS_PduR_00381, SWS_PduR_00301, SWS_PduR_00100
 */
void PduR_CanTpTxConfirmation(PduIdType id, Std_ReturnType result);
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#endif /* PDUR_CANTP_H */

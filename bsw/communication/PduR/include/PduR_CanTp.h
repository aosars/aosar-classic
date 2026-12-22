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

#include "PduR_Cfg.h"
#include "PduR_Com.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief A zero count omits all CanTp receive callbacks. */
#ifndef PDUR_TP_RX_ROUTE_COUNT
#define PDUR_TP_RX_ROUTE_COUNT 0u
#endif /* !defined(PDUR_TP_RX_ROUTE_COUNT) */

/* A negative count selects neither receive callbacks nor CanTp's
 * zero-route rejection. Wider preprocessing can hide it from C. */
#if (PDUR_TP_RX_ROUTE_COUNT) < 0
#error "Negative PDUR_TP_RX_ROUTE_COUNT"
#endif /* (PDUR_TP_RX_ROUTE_COUNT) < 0 */

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/**
 * @brief Offer the first frame to the mapped Com receive I-PDU.
 * @param[in] id Local TP receive callback handle.
 * @param[in] info Caller-owned preview borrowed until return. Supply
 * SduLength readable bytes and the configured SDU address, if any.
 * NULL_PTR is valid without preview data or required metadata.
 * @param[in] TpSduLength Total SDU bytes, or zero for unknown length.
 * @param[out] bufferSizePtr Non-null caller storage borrowed until return.
 * On success Com writes available bytes. Rejection preserves the value.
 * @retval BUFREQ_OK Accepted. Deliver the preview once via CopyRxData.
 * @retval BUFREQ_E_OVFL The requested SDU exceeds Com capacity.
 * @retval BUFREQ_E_NOT_OK Invalid call or unavailable destination.
 * @note Synchronous. Distinct IDs may overlap. Serialize the same ID through
 * return and drain old callbacks after a stop before reusing it. Development
 * errors stop execution with DET enabled.
 * @see SWS_PduR_00507, SWS_PduR_00549, SWS_PduR_00623, SWS_PduR_00821
 */
BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr);

/**
 * @brief Forward one segment or query remaining receive capacity.
 * @param[in] id Local TP receive callback handle.
 * @param[in] info Non-null caller descriptor borrowed until return with
 * SduLength readable bytes disjoint from Com storage. A zero-byte query
 * permits a null payload pointer.
 * @param[out] bufferSizePtr Non-null caller storage borrowed until return.
 * Only success writes the remaining capacity in bytes.
 * @retval BUFREQ_OK Segment copied or capacity queried.
 * @retval BUFREQ_E_NOT_OK Invalid request or Com rejected the segment.
 * @note Synchronous. Serialize calls per ID. Distinct IDs may overlap.
 * Development errors stop execution with DET enabled.
 * @see SWS_PduR_00512, SWS_PduR_00428
 */
BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr);

/**
 * @brief Forward the terminal receive result without local recovery.
 * @param[in] id Local TP receive callback handle.
 * @param[in] result E_OK for a complete SDU or E_NOT_OK on failure.
 * @note Synchronous. Serialize each ID through return and drain stopped
 * sessions before reuse. Distinct IDs may overlap. PduR checks state and
 * handle, Com checks the result. Each module uses its own DET switch.
 * @see SWS_PduR_00375, SWS_PduR_00429, SWS_PduR_00207
 */
void PduR_CanTpRxIndication(PduIdType id, Std_ReturnType result);
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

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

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
 * @file PduR_LSduR.h
 * @brief Declare receive and transmit callbacks from LSduR.
 */

#ifndef PDUR_LSDUR_H
#define PDUR_LSDUR_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"

/**
 * @brief Forward one received PDU to Com.
 *
 * @param[in] RxPduId PduR input handle selected by LSduR.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       Borrow the descriptor, payload and any configured
 *                       four-byte CAN_ID_32 read-only until return.
 * @note Reentrant only for different RxPduId values. The serial host
 *       does not exercise concurrent calls. PduR forwards the original
 *       descriptor and byte count synchronously without buffering or
 *       checking the length.
 * @warning An offline router, invalid handle or null pointer prevents
 *          dispatch. Development detection reports the error to Det
 *          with the LSduR module ID as the instance and stops execution.
 * @see SWS_PduR_00362
 */
void PduR_LSduRRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

#if (PDUR_TX_ROUTE_COUNT) > 0u
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/**
 * @brief Fetch the current payload synchronously from Com.
 * @param[in] TxPduId Local destination handle.
 * @param[in,out] PduInfoPtr Borrow the caller's non-null descriptor and
 *                           non-null writable SDU until return. SduLength
 *                           gives capacity in bytes on entry and bytes
 *                           copied on success.
 * @retval E_OK Payload delivered. Caller metadata is untouched.
 * @retval E_NOT_OK Rejected. The host leaves descriptor and SDU unchanged.
 * @note Reentrant for different handles only. No confirmation is generated.
 * @warning Development errors terminate execution with host DET enabled.
 * @see SWS_PduR_00369, SWS_PduR_00430, SWS_PduR_00661
 */
Std_ReturnType PduR_LSduRTriggerTransmit(PduIdType TxPduId,
                                         PduInfoType *PduInfoPtr);
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

/**
 * @brief Map a confirmation from LSduR to Com and preserve its result.
 *
 * @param[in] TxPduId Local confirmation handle selected by LSduR.
 * @param[in] result E_OK for success or E_NOT_OK for failure.
 * @note Reentrant for different TxPduId values only.
 * @warning An offline router or invalid handle prevents forwarding.
 *          Development detection stops execution on the host.
 * @see SWS_PduR_00365
 */
void PduR_LSduRTxConfirmation(PduIdType TxPduId, Std_ReturnType result);
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

#endif /* PDUR_LSDUR_H */

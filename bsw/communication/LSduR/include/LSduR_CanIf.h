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
 * @file LSduR_CanIf.h
 * @brief Declare receive and transmit callbacks from CanIf.
 */

#ifndef LSDUR_CANIF_H
#define LSDUR_CANIF_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"

/**
 * @brief Forward one received PDU to PduR.
 *
 * @param[in] RxPduId LSduR input handle selected by CanIf.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       Borrow the descriptor, payload and any configured
 *                       four-byte CAN_ID_32 read-only until return.
 * @note Reentrant only for different RxPduId values. The serial host
 *       does not exercise concurrent calls. LSduR forwards the original
 *       descriptor and byte count synchronously without buffering or
 *       checking the length.
 * @warning An offline router, invalid handle or null pointer prevents
 *          dispatch. Development detection reports the error to Det
 *          with the CanIf module ID as the instance and stops execution.
 * @see CP_SWS_LSduR_91011
 */
void LSduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

#if ((LSDUR_TX_ROUTE_COUNT) > 0u) || ((LSDUR_NM_ROUTE_COUNT) > 0u)
/**
 * @brief Forward a CanIf confirmation to PduR or BusNm with its result.
 *
 * @param[in] TxPduId Local confirmation handle selected by CanIf.
 * @param[in] result E_OK for success or E_NOT_OK for failure.
 * @note Reentrant for different TxPduId values only.
 * @warning An offline router or invalid handle prevents forwarding.
 *          Development detection stops execution on the host.
 * @see CP_SWS_LSduR_91013 (draft)
 */
void LSduR_CanIfTxConfirmation(PduIdType TxPduId, Std_ReturnType result);
#endif /* ((LSDUR_TX_ROUTE_COUNT) > 0u) || ((LSDUR_NM_ROUTE_COUNT) > 0u) */

#endif /* LSDUR_CANIF_H */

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
 * @file LSduR_PduR.h
 * @brief Declare the transmit service called by PduR.
 */

#ifndef LSDUR_PDUR_H
#define LSDUR_PDUR_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"

#if (LSDUR_TX_ROUTE_COUNT) > 0u
/**
 * @brief Forward a direct transmit request to CanIf without buffering.
 *
 * @param[in] TxPduId Local source handle selected by PduR.
 * @param[in] PduInfoPtr Non-null descriptor. Direct routes require SduLength
 *                       readable bytes. Pull routes allow a null SDU.
 *                       Borrow all inputs read-only until return.
 *                       CAN_ID_32 routes require four readable bytes
 *                       in MetaDataPtr, separate from SduLength.
 * @retval E_OK CanIf accepted the request.
 * @retval E_NOT_OK Request rejected locally or by CanIf.
 * @note Reentrant for different TxPduId values only. CanIf receives
 *       the original descriptor and checks the length against its format.
 * @warning An offline router, invalid handle or missing input prevents
 *          forwarding. Development detection stops execution on the host.
 * @see CP_SWS_LSduR_91009 (draft)
 */
Std_ReturnType LSduR_PduRTransmit(PduIdType TxPduId,
                                  const PduInfoType *PduInfoPtr);
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

#endif /* LSDUR_PDUR_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Com.h
 * @brief Declare the transmit service called by Com.
 */

#ifndef PDUR_COM_H
#define PDUR_COM_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"

#if (PDUR_TX_ROUTE_COUNT) > 0u
/**
 * @brief Forward a direct transmit request to LSduR without buffering.
 *
 * @param[in] TxPduId Local source handle selected by Com.
 * @param[in] PduInfoPtr Non-null descriptor with SduLength readable bytes.
 *                       Borrow all inputs read-only until return.
 *                       CAN_ID_32 routes require four readable bytes
 *                       in MetaDataPtr, separate from SduLength.
 * @retval E_OK LSduR accepted the request.
 * @retval E_NOT_OK Request rejected locally or by LSduR.
 * @note Reentrant for different TxPduId values only. PduR forwards the
 *       original descriptor synchronously without checking the length.
 * @warning An offline router, invalid handle or null pointer prevents
 *          forwarding. Development detection stops execution on the host.
 * @see SWS_PduR_00406
 */
Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr);
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

#endif /* PDUR_COM_H */

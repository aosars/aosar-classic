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
 * @file PduR_Com.h
 * @brief Declare the transmit service called by Com.
 */

#ifndef PDUR_COM_H
#define PDUR_COM_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"

#if defined(PDUR_COM_RELEASE_RX_BUFFER) && \
    ((PDUR_COM_RELEASE_RX_BUFFER) == STD_ON)
/**
 * @brief Return one retained source to the configured IF provider.
 * @param[in] RxPduId Com destination handle for the completed reception.
 * @note Synchronous. Serialize by handle. Requires an external provider.
 * @see SWS_PduR_91002, SWS_PduR_00951
 */
void PduR_ComReleaseRxBuffer(PduIdType RxPduId);
#endif /* PduR release binding */

/** @brief TP sources follow the NORMAL source range. */
#ifndef PDUR_TP_TX_ROUTE_COUNT
#define PDUR_TP_TX_ROUTE_COUNT 0u
#endif /* !defined(PDUR_TP_TX_ROUTE_COUNT) */

/* A negative count would omit both TP dispatch and the zero-route
 * bounds check, even when the C value passes the table assertion. */
#if (PDUR_TP_TX_ROUTE_COUNT) < 0
#error "Negative PDUR_TP_TX_ROUTE_COUNT"
#endif /* (PDUR_TP_TX_ROUTE_COUNT) < 0 */

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
/**
 * @brief Request cancellation on one enabled TP route.
 * @param[in] TxPduId Local source handle, independent of the CanTp handle.
 * @retval E_OK CanTp accepted cancellation and may confirm inline.
 * @retval E_NOT_OK Disabled, rejected or invalid route.
 * @note Synchronous. Serialize by source. DET stops on development errors.
 * @see SWS_PduR_00769, SWS_PduR_00710, SWS_PduR_00722, SWS_PduR_00700
 */
Std_ReturnType PduR_ComCancelTransmit(PduIdType TxPduId);
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#if ((PDUR_TX_ROUTE_COUNT) > 0u) || ((PDUR_TP_TX_ROUTE_COUNT) > 0)
/**
 * @brief Forward one transmit request to LSduR or CanTp.
 *
 * @param[in] TxPduId Local source handle selected by Com.
 * @param[in] PduInfoPtr Non-null descriptor. Direct routes require SduLength
 *                       readable bytes. Pull routes allow a null SDU.
 *                       Borrow the descriptor and metadata through return.
 *                       Only a retained IF peer may keep accepted SDU bytes
 *                       until confirmation or stop.
 *                       Supply four CAN_ID_32 bytes in platform order or
 *                       the configured TP address (1, 2, 4 or 5 bytes)
 *                       in MetaDataPtr, separate from SduLength.
 * @retval E_OK The destination accepted the request.
 * @retval E_NOT_OK Request rejected locally, by LSduR or by CanTp.
 * @note Reentrant for different TxPduId values only. PduR forwards the
 *       original descriptor synchronously without checking the length.
 * @warning An offline router, invalid handle or missing input prevents
 *          forwarding. Development detection stops execution on the host.
 * @see SWS_PduR_00406
 */
Std_ReturnType PduR_ComTransmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr);
#endif /* NORMAL or TP sources */

#endif /* PDUR_COM_H */

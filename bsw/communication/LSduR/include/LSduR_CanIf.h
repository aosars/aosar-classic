/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_CanIf.h
 * @brief Declare the synchronous receive callback from CanIf.
 */

#ifndef LSDUR_CANIF_H
#define LSDUR_CANIF_H

#include "ComStack_Types.h"

/**
 * @brief Forward one received PDU to PduR.
 *
 * @param[in] RxPduId LSduR input handle selected by CanIf.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       Both are borrowed read-only until return.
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

#endif /* LSDUR_CANIF_H */

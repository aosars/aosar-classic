/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_LSduR.h
 * @brief Declare the synchronous receive callback from LSduR.
 */

#ifndef PDUR_LSDUR_H
#define PDUR_LSDUR_H

#include "ComStack_Types.h"

/**
 * @brief Forward one received PDU to Com.
 *
 * @param[in] RxPduId PduR input handle selected by LSduR.
 * @param[in] PduInfoPtr Non-null descriptor with a non-null payload.
 *                       Both are borrowed read-only until return.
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

#endif /* PDUR_LSDUR_H */

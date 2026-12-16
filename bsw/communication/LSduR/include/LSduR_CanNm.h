/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_CanNm.h
 * @brief Request singlecast transmission of a network management PDU.
 */

#ifndef LSDUR_CANNM_H
#define LSDUR_CANNM_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Route one CanNm request through the configured CanIf handle.
 * @param[in] TxPduId NM source handle.
 * @param[in] PduInfoPtr Payload borrowed until return.
 * @retval E_OK CanIf accepted the write for asynchronous confirmation.
 * @retval E_NOT_OK Invalid route or payload, offline or busy.
 */
Std_ReturnType LSduR_CanNmTransmit(PduIdType TxPduId,
                                   const PduInfoType *PduInfoPtr);

#endif /* LSDUR_CANNM_H */

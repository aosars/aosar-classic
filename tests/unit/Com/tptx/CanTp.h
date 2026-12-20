/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanTp.h
 * @brief Synchronous TP peer used only for Com and PduR acceptance.
 */
#ifndef CANTP_H
#define CANTP_H

#include "ComStack_Types.h"
#include "Std_Types.h"

#define CANTP_MODULE_ID 35u

/**
 * @brief Record an attempt and optionally finish it inline.
 * @param[in] id Lower N-SDU handle from PduR.
 * @param[in] info Non-null descriptor borrowed for this call, with the
 * full SDU and three address bytes for STREAM only.
 * @retval E_OK Accepted, possibly already confirmed.
 * @retval E_NOT_OK Rejected without taking ownership.
 * @note Serial test peer. Calls Com only through PduR.
 */
Std_ReturnType CanTp_Transmit(PduIdType id, const PduInfoType *info);

/**
 * @brief Simulate cancellation of STREAM during serial timeout handling.
 * @param[in] id Lower N-SDU handle for STREAM.
 * @retval E_OK Delivered the final failure inline.
 * @retval E_NOT_OK Refused. The original session is still active.
 */
Std_ReturnType CanTp_CancelTransmit(PduIdType id);
#endif /* CANTP_H */

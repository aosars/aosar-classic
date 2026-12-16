/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Can.h
 * @brief Declare the host CAN driver entry point used by CanIf.
 */

#ifndef CAN_H
#define CAN_H

#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/**
 * @brief Request a non-blocking write to one transmit mailbox.
 *
 * @param[in] Hth Configured transmit hardware object on a started controller.
 * @param[in] PduInfo Standard frame with 1 to 8 readable bytes or up to 64
 *                    with AOSAR_CAN_FD_FLAG. Borrowed until return.
 * @retval E_OK Frame and software handle copied for later confirmation.
 * @retval CAN_BUSY Mailbox occupied. The earlier request is unchanged.
 * @retval E_NOT_OK Request rejected without scheduling a confirmation.
 * @note The host serializes driver access. No callback occurs during a
 *       write. CanIf owns PDU mode checks and interprets swPduHandle.
 * @see SWS_Can_00233
 */
Std_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo);

#endif /* CAN_H */

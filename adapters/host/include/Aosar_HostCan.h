/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Aosar_HostCan.h
 * @brief Drive the single simulated transmit mailbox from one host task.
 */

#ifndef AOSAR_HOST_CAN_H
#define AOSAR_HOST_CAN_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Completed standard Classical CAN or CAN FD frame. */
typedef struct
{
    Can_IdType CanId;      /**< Eleven-bit ID with optional FD flag. */
    PduIdType SwPduHandle; /**< Opaque confirmation handle from Can_Write. */
    uint8 Length;          /**< Wire length in bytes, including FD padding. */
    uint8 Data[AOSAR_CAN_FD_MAX_LEN]; /**< Payload with zero padding. */
} Aosar_HostCanFrameType;

/**
 * @brief Mirror the controller mode before notifying CanIf.
 *
 * @param[in] Mode Only CAN_CS_STARTED permits writes. Any other mode
 *                 discards a pending frame without a success callback.
 * @note Start with an inactive controller. A repeated start preserves
 *       the pending frame. PDU mode changes do not change this state.
 */
void Aosar_HostCanSetMode(Can_ControllerStateType Mode);

/**
 * @brief Check whether a successful confirmation is still on the call stack.
 * @retval TRUE Defer lifecycle changes until the callback returns.
 * @retval FALSE No driver confirmation is running.
 * @note Query from the serial host task only.
 */
boolean Aosar_HostCanIsConfirming(void);

/**
 * @brief Simulate successful transmission of the current mailbox contents.
 *
 * @param[out] Frame Non-null caller storage for the completed frame.
 * @retval TRUE Mailbox released and CanIf_TxConfirmation called once.
 * @retval FALSE Empty mailbox, nested completion or null output.
 *               No state or output changed.
 * @note Invoke explicitly after Can_Write returns. The callback may submit
 *       a new frame. There is no completion queue or background thread.
 */
boolean Aosar_HostCanComplete(Aosar_HostCanFrameType *Frame);

#endif /* AOSAR_HOST_CAN_H */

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
    uint16 BaudRateConfigID; /**< Rate profile captured at acceptance. */
} Aosar_HostCanFrameType;

/**
 * @brief Hold new writes while the last online confirmation is pending.
 * @param[in] Drain TRUE to start or continue draining, FALSE to cancel.
 * @retval TRUE Safe to switch modes or drain cancelled.
 * @retval FALSE Wait for completion or a fault before switching to Silent.
 * @note The serial task switches modes immediately when the drain finishes.
 */
boolean Aosar_HostCanDrainTx(boolean Drain);

/**
 * @brief Inject a bus-off event on the running host controller.
 * @param[in] Controller Configured controller handle.
 * @retval TRUE Controller stopped and CanIf notified once.
 * @retval FALSE Invalid handle, inactive controller or nested event.
 * @note No ordinary mode indication or automatic restart follows.
 * @see SWS_Can_00020, SWS_Can_00274
 */
boolean Aosar_HostCanBusOff(uint8 Controller);

/**
 * @brief Check whether the driver is notifying CanIf.
 * @retval TRUE Defer lifecycle changes until the callback returns.
 * @retval FALSE No driver callback is running.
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

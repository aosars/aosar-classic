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
 * @file Aosar_HostCan.h
 * @brief Drive one simulated transmit mailbox per controller in one host task.
 */

#ifndef AOSAR_HOST_CAN_H
#define AOSAR_HOST_CAN_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Completed Classical CAN or CAN FD frame. */
typedef struct
{
    Can_IdType CanId;      /**< Full ID including IDE and FD flags. */
    PduIdType SwPduHandle; /**< Opaque confirmation handle from Can_Write. */
    uint8 Length;          /**< Wire length in bytes, including FD padding. */
    uint8 Data[AOSAR_CAN_FD_MAX_LEN]; /**< Payload with zero padding. */
    uint16 BaudRateConfigID; /**< Rate profile captured at acceptance. */
} Aosar_HostCanFrameType;

/**
 * @brief Drain the default controller (CANIF_CONTROLLER_ID).
 * @param[in] Drain TRUE to start or continue draining, FALSE to cancel.
 * @retval TRUE Safe to switch modes or drain cancelled.
 * @retval FALSE Wait for completion or a fault before switching to Silent.
 * @note Release with FALSE after closing the Tx gate or cancelling the switch.
 */
boolean Aosar_HostCanDrainTx(boolean Drain);

/**
 * @brief Drain a single controller without blocking another network.
 * @param[in] Controller Configured controller ID.
 * @param[in] Drain TRUE holds new writes even after completion.
 *                  FALSE releases the hold.
 * @retval TRUE Ready for a mode switch or drain cancelled.
 * @retval FALSE Invalid controller or frame still pending.
 */
boolean Aosar_HostCanDrainController(uint8 Controller, boolean Drain);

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
 * @brief Complete the controller selected by CANIF_CONTROLLER_ID.
 * @param[out] Frame Non-null output, unchanged on failure.
 * @retval TRUE A frame was delivered.
 * @retval FALSE No completion was possible.
 * @note Call after Can_Write returns. The same serial task and callback
 *       restrictions apply as for Aosar_HostCanCompleteController.
 * @see Aosar_HostCanCompleteController
 */
boolean Aosar_HostCanComplete(Aosar_HostCanFrameType *Frame);

/**
 * @brief Simulate successful transmission on one controller.
 * @param[in] Controller Configured controller ID.
 * @param[out] Frame Non-null caller storage for the completed frame.
 * @retval TRUE Mailbox released and CanIf_TxConfirmation called once.
 * @retval FALSE Invalid controller, empty mailbox, nested completion or
 *               null output. No state or output changed.
 * @note Invoke explicitly after Can_Write returns. The callback may submit
 *       a new frame. There is no completion queue or background thread.
 */
boolean Aosar_HostCanCompleteController(uint8 Controller,
                                        Aosar_HostCanFrameType *Frame);

#endif /* AOSAR_HOST_CAN_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can_tx.h
 * @brief Connect the host mailbox to the completion event.
 */

#ifndef AOSAR_HOST_CAN_TX_H
#define AOSAR_HOST_CAN_TX_H

#include "Aosar_HostCan.h"
#include "Std_Types.h"

/** @brief Set only while the driver calls CanIf on the serial host task. */
extern boolean Can_Confirming;

/**
 * @brief Consume one frame before invoking the upper layer.
 * @param[out] frame Non-null storage, unchanged if no frame is pending.
 * @retval TRUE Frame copied and mailbox released.
 * @retval FALSE No pending frame.
 */
boolean Can_TakeTxFrame(Aosar_HostCanFrameType *frame);

#endif /* AOSAR_HOST_CAN_TX_H */

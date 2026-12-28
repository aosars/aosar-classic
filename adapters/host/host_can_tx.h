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
 * @param[in] controller Controller to complete.
 * @param[out] frame Non-null storage, unchanged if no frame is pending.
 * @retval TRUE Frame copied and mailbox released.
 * @retval FALSE No pending frame.
 */
boolean Can_TakeTxFrame(uint8 controller, Aosar_HostCanFrameType *frame);

#endif /* AOSAR_HOST_CAN_TX_H */

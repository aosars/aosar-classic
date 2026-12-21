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
 * @file CanTp_Internal.h
 * @brief Share transport channel ownership with the periodic task.
 */

#ifndef CANTP_INTERNAL_H
#define CANTP_INTERNAL_H

#include "CanTp.h"
#include "CanTp_Cfg.h"
#include "Std_Types.h"

/** @brief Cleared storage must select the off state at power-up.
 * @see SWS_CanTp_00027, SWS_CanTp_00161, SWS_CanTp_00168
 */
typedef enum
{
    CANTP_OFF = 0, /**< No configuration or pending work. */
    CANTP_ON       /**< Initialized, including idle channels. */
} CanTp_StateType;

/** @brief The two directions never share a running deadline. */
typedef struct
{
    boolean Active; /**< FALSE denotes Rx or Tx WAIT, independent of expiry. */
    uint32 RemainingUs; /**< Microseconds left, zero when idle or expired. */
} CanTp_DirectionType;

/** @brief Independent state for the N-SDUs assigned to one channel. */
typedef struct
{
    CanTp_DirectionType Rx; /**< Incoming data and outgoing FC. */
    CanTp_DirectionType Tx; /**< Outgoing data and incoming FC. */
} CanTp_ChannelType;

/** @brief Module-owned state accessed only by the serial task. */
typedef struct
{
    CanTp_StateType State; /**< ON only after successful initialization. */
    const CanTp_ConfigType *Config; /**< Immutable ECU tables, null when off. */
    CanTp_ChannelType
        Channels[CANTP_CHANNEL_CAPACITY]; /**< Indexed by Link.Channel. */
} CanTp_RuntimeType;

/** @brief Cleared on power-up, shutdown and successful initialization. */
extern CanTp_RuntimeType CanTp_Runtime;

#endif /* CANTP_INTERNAL_H */

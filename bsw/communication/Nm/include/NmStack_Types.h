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
 * @file NmStack_Types.h
 * @brief Define the mode, state and protocol of a logical network.
 */

#ifndef NMSTACK_TYPES_H
#define NMSTACK_TYPES_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/**
 * @brief Operational mode visible to the communication manager.
 * @see SWS_Nm_00274
 */
typedef enum
{
    NM_MODE_BUS_SLEEP,
    NM_MODE_PREPARE_BUS_SLEEP,
    NM_MODE_SYNCHRONIZE,
    NM_MODE_NETWORK
} Nm_ModeType;

/**
 * @brief Protocol-independent state encodings.
 * @see SWS_Nm_00275
 */
typedef enum
{
    NM_STATE_UNINIT = 0x00,
    NM_STATE_BUS_SLEEP = 0x01,
    NM_STATE_PREPARE_BUS_SLEEP = 0x02,
    NM_STATE_READY_SLEEP = 0x03,
    NM_STATE_NORMAL_OPERATION = 0x04,
    NM_STATE_REPEAT_MESSAGE = 0x05,
    NM_STATE_SYNCHRONIZE = 0x06,
    NM_STATE_OFFLINE = 0x07
} Nm_StateType;

/**
 * @brief OsekNm uses the generic BusNm choice.
 * @see ECUC_Nm_00218
 */
typedef enum
{
    NM_BUSNM_CANNM,
    NM_BUSNM_FRNM,
    NM_BUSNM_UDPNM,
    NM_BUSNM_GENERICNM,
    NM_BUSNM_J1939NM,
    NM_BUSNM_LOCALNM,
    NM_BUSNM_UNDEF = 0xFF
} Nm_BusNmType;

#endif /* NMSTACK_TYPES_H */

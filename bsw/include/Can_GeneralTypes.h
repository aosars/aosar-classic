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
 * @file Can_GeneralTypes.h
 * @brief Share CAN identifiers, hardware objects and controller states.
 */

#ifndef CAN_GENERAL_TYPES_H
#define CAN_GENERAL_TYPES_H

#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Encoded arbitration ID and frame format.
 *
 * Bit 31 selects extended IDs. Bit 30 selects FD even for short frames.
 * @see SWS_Can_00416
 */
typedef uint32 Can_IdType;

/** @name Host frame format and payload limits in bytes
 * @{ */
#define AOSAR_CAN_EXTENDED_FLAG   0x80000000u
#define AOSAR_CAN_EXTENDED_ID_MAX 0x1FFFFFFFu
#define AOSAR_CAN_FD_FLAG         0x40000000u
#define AOSAR_CAN_STANDARD_ID_MAX 0x7FFu
#define AOSAR_CAN_CLASSIC_MAX_LEN 8u
#define AOSAR_CAN_FD_MAX_LEN      64u
/** @} */

/**
 * @brief Shared HRH and HTH number space.
 * @see SWS_Can_00429
 */
typedef uint8 Can_HwHandleType;

/**
 * @brief CAN transceiver operating modes.
 * @see SWS_CanTrcv_00163
 */
typedef enum
{
    CANTRCV_TRCVMODE_NORMAL = 0x00,
    CANTRCV_TRCVMODE_SLEEP,
    CANTRCV_TRCVMODE_STANDBY
} CanTrcv_TrcvModeType;

/**
 * @brief Controller state reported by the driver.
 * @see SWS_Can_91013
 */
typedef enum
{
    CAN_CS_UNINIT = 0x00,  /**< No initialized controller state. */
    CAN_CS_STARTED = 0x01, /**< Controller running. PDU mode still applies. */
    CAN_CS_STOPPED = 0x02, /**< Controller stopped. */
    CAN_CS_SLEEP = 0x03    /**< Controller in sleep mode. */
} Can_ControllerStateType;

/* MISRA C:2025 D4.8. Drivers and CanIf construct Can_HwType and
 * Can_PduType directly. Keep both layouts in the shared interface
 * even for users that only see callback or service prototypes. */
/**
 * @brief Mailbox identity borrowed by CanIf for one receive indication.
 * @see SWS_CAN_00496
 */
typedef struct
{
    Can_IdType CanId;     /**< Complete ID including format bits. */
    Can_HwHandleType Hoh; /**< Receive hardware object on this controller. */
    uint8 ControllerId;   /**< Controller that received the frame. */
} Can_HwType;

/**
 * @brief No transmit mailbox available.
 * @see SWS_Can_00039
 */
#define CAN_BUSY 0x02u

/**
 * @brief Transmit request borrowed by Can_Write until it returns.
 * @see SWS_Can_00415
 */
typedef struct
{
    PduIdType swPduHandle; /**< Handle returned to CanIf on success. */
    uint8 length;          /**< Payload length in bytes, independent of DLC. */
    Can_IdType id;         /**< Encoded arbitration ID and frame format. */
    uint8 *sdu;            /**< Read-only for direct transmission. */
} Can_PduType;

#endif /* CAN_GENERAL_TYPES_H */

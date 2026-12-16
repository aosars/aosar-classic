/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Can_GeneralTypes.h
 * @brief Share CAN identifiers, hardware objects and controller states.
 */

#ifndef CAN_GENERAL_TYPES_H
#define CAN_GENERAL_TYPES_H

#include "Std_Types.h"

/**
 * @brief Encoded arbitration ID and frame format.
 *
 * Bit 31 selects extended IDs and bit 30 selects FD. Both bits must be
 * clear for the standard Classical CAN frames accepted by the host.
 * @see SWS_Can_00416
 */
typedef uint32 Can_IdType;

/**
 * @brief Hardware object handle for the two host HRHs.
 * @see SWS_Can_00429
 */
typedef uint8 Can_HwHandleType;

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

#endif /* CAN_GENERAL_TYPES_H */

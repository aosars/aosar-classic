/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_can.h
 * @brief Describe the simulated CAN device and decode host frames.
 */

#ifndef AOSAR_TEST_HOST_CAN_H
#define AOSAR_TEST_HOST_CAN_H

#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

#include <stddef.h>

/** @brief Frame kind supplied by the test independently of the CAN ID. */
typedef enum
{
    HOST_CAN_STANDARD_DATA, /**< Supported Classical CAN data frame. */
    HOST_CAN_EXTENDED_DATA, /**< Unsupported extended identifier. */
    HOST_CAN_FD,            /**< Unsupported CAN FD frame. */
    HOST_CAN_REMOTE         /**< Unsupported remote request. */
} host_can_format;

/** @brief Classical CAN input borrowed for one synchronous indication. */
typedef struct
{
    Can_HwType mailbox;     /**< CAN ID, hardware handle and controller. */
    host_can_format format; /**< Only standard data frames are accepted. */
    uint8 dlc;              /**< Raw DLC, 0 to 15. Codes 9 to 15 mean 8 B. */
    uint8 *data;            /**< Non-null payload owned by the caller. */
    size_t capacity;        /**< Readable bytes available at data. */
} host_can_frame;

/** @brief Test-owned device. Only the fixture changes mode while attached. */
typedef struct
{
    uint8 controller;             /**< Configured controller handle. */
    uint16 hrh_count;             /**< All HRHs, including unused ones. */
    Can_ControllerStateType mode; /**< CAN_CS_UNINIT indicates a free device. */
} host_can_device;

/**
 * @brief Decode a frame without dispatching it or changing controller state.
 *
 * @param[in] device Started controller that received the frame.
 * @param[in] frame Frame with a non-null payload covering the decoded length.
 * @param[out] pdu Writable descriptor borrowing the caller's data.
 * @retval TRUE The descriptor holds the actual byte count and no metadata.
 * @retval FALSE Invalid input or inactive device. The output is unchanged.
 * @note Only host_rx_inject() may forward the descriptor to CanIf.
 */
boolean host_can_decode(const host_can_device *device,
                        const host_can_frame *frame, PduInfoType *pdu);

#endif /* AOSAR_TEST_HOST_CAN_H */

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
    HOST_CAN_EXTENDED_DATA, /**< Extended Classical CAN data frame. */
    HOST_CAN_FD,            /**< Standard CAN FD data frame. */
    HOST_CAN_EXTENDED_FD,   /**< Extended CAN FD data frame. */
    HOST_CAN_REMOTE         /**< Unsupported remote request. */
} host_can_format;

/** @brief CAN input borrowed for one synchronous indication. */
typedef struct
{
    Can_HwType mailbox;     /**< Raw 11- or 29-bit ID, HRH and controller. */
    host_can_format format; /**< Identifier width and frame type. */
    uint8 dlc;              /**< Raw DLC, 0 to 15. Format selects byte count. */
    uint8 *data;            /**< Non-null payload owned by the caller. */
    size_t capacity;        /**< Readable bytes available at data. */
} host_can_frame;

/** @brief Test-owned resources. The host driver owns the controller mode. */
typedef struct
{
    uint8 controller; /**< Configured controller handle. */
    uint16 hrh_count; /**< All HRHs, including unused ones. */
} host_can_device;

/**
 * @brief Decode a frame without dispatching it or changing controller state.
 *
 * @param[in] device Started controller that received the frame.
 * @param[in] frame Frame with a non-null payload covering the decoded length.
 * @param[out] mailbox Non-null output with format encoded in CanId.
 * @param[out] pdu Non-null descriptor borrowing the caller's data.
 * @retval TRUE The descriptor holds the actual byte count and no metadata.
 * @retval FALSE Invalid input or inactive device. Outputs unchanged.
 * @note Only host_rx_inject() may forward the descriptor to CanIf.
 */
boolean host_can_decode(const host_can_device *device,
                        const host_can_frame *frame, Can_HwType *mailbox,
                        PduInfoType *pdu);

#endif /* AOSAR_TEST_HOST_CAN_H */

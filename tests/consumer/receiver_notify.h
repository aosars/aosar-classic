/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver_notify.h
 * @brief Declare signal notifications for the serial C99 application.
 */

#ifndef AOSAR_TEST_RECEIVER_NOTIFY_H
#define AOSAR_TEST_RECEIVER_NOTIFY_H

#include "ComStack_Types.h"

/**
 * @brief Count status and FD group receptions independently.
 * @param[in] handle Rx user handle, zero for status.
 */
void receiver_rx_ack(CbkHandleIdType handle);

/**
 * @brief Count rejected status bytes.
 * @param[in] handle Expected to be zero for the status signal.
 */
void receiver_invalid(CbkHandleIdType handle);

/**
 * @brief Count the FD tail's three-tick deadlines.
 * @param[in] handle Expected to be 0x703 for the FD tail.
 */
void receiver_rx_timeout(CbkHandleIdType handle);

/**
 * @brief Record an unexpected notification in this transfer.
 * @param[in] handle Unused user handle.
 */
void receiver_unexpected(CbkHandleIdType handle);

/**
 * @brief Count acknowledgements for the three FD transfers.
 * @param[in] handle Tx user handle in the range 0x412..0x414.
 */
void receiver_fd_ack(CbkHandleIdType handle);

/**
 * @brief Count Tx timeouts and resubmit the FD byte on its deadline.
 * @param[in] handle Tx user handle, 0x412 for the FD byte.
 */
void receiver_timeout(CbkHandleIdType handle);

#endif /* AOSAR_TEST_RECEIVER_NOTIFY_H */

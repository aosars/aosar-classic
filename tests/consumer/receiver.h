/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver.h
 * @brief Expose the host-three receiver without any BSW headers.
 */

#ifndef AOSAR_TEST_RECEIVER_H
#define AOSAR_TEST_RECEIVER_H

/**
 * @brief Start serial reception and check the initial signal values.
 * @retval 0 Reception started with the configured initial values.
 * @retval 1 Startup failed or the initial values differed.
 */
int receiver_start(void);

/**
 * @brief Offer a frame and check the three byte signals after filtering.
 *     With user notifications, follow a full status frame with an invalid
 *     byte and verify retention.
 * @param[in] id Standard CAN identifier.
 * @param[in] length Bytes to deliver from the fixed four-byte payload.
 * @param[in] status Expected status byte.
 * @param[in] wheel Expected wheel byte.
 * @param[in] battery Expected battery byte.
 * @retval 0 All signals match.
 * @retval 1 Invalid length, unexpected values or incorrect notifications.
 */
int receiver_check(unsigned id, unsigned length, unsigned status,
                   unsigned wheel, unsigned battery);

/**
 * @brief Trigger an FD frame and check the signal at bit position 504.
 * @retval 0 The received frame matches the configured FD payload.
 * @retval 1 Transmission failed or the completed frame differed.
 */
int receiver_send_fd(void);

#endif /* AOSAR_TEST_RECEIVER_H */

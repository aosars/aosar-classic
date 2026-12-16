/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file receiver.h
 * @brief Expose the three-route receiver without any BSW headers.
 */

#ifndef AOSAR_TEST_RECEIVER_H
#define AOSAR_TEST_RECEIVER_H

/**
 * @brief Start serial reception and check the initial signal values.
 * @return Zero on success.
 */
int receiver_start(void);

/**
 * @brief Offer a frame and check the three byte signals after filtering.
 * @param[in] id Standard CAN identifier.
 * @param[in] length Bytes to deliver from the fixed four-byte payload.
 * @param[in] status Expected status byte.
 * @param[in] wheel Expected wheel byte.
 * @param[in] battery Expected battery byte.
 * @return Zero if all signals match.
 */
int receiver_check(unsigned id, unsigned length, unsigned status,
                   unsigned wheel, unsigned battery);

#endif /* AOSAR_TEST_RECEIVER_H */

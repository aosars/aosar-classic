/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file tx_ack.h
 * @brief Observe the host-three signal and group success bindings.
 */

#ifndef TEST_TX_ACK_H
#define TEST_TX_ACK_H

/** @brief Reset the serial callback counts before each test. */
void tx_ack_reset(void);

/**
 * @brief Check all bound handles, including untouched PENDING signals.
 * @param[in] command Successes per Command signal.
 * @param[in] fdData Successes for FdByte and the FdRecord group each.
 * @param[in] page Successes for the FdPage array group.
 */
void tx_ack_check(unsigned command, unsigned fdData, unsigned page);

#endif /* TEST_TX_ACK_H */

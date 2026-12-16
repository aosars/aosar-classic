/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file host_pn.h
 * @brief Check the simulated transceiver notification in the C99 consumer.
 */

#ifndef HOST_PN_H
#define HOST_PN_H

#include "Std_Types.h"

/**
 * @brief Inspect the last simulated CanNm notification on the host task.
 * @retval TRUE The last notification matched the configured network.
 * @retval FALSE No notification yet or the network did not match.
 */
boolean host_pn_available(void);

#endif /* HOST_PN_H */

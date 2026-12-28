/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file route_ack.h
 * @brief Observe the serial Com callback without replacing the transport.
 */
#ifndef TEST_ROUTE_ACK_H
#define TEST_ROUTE_ACK_H

#include "ComStack_Types.h"
#include "Dem.h"
#include "Std_Types.h"

/** @brief Successful Com notifications since test startup. */
extern uint32 route_ack_count;
/** @brief Most recent application callback handle, valid after a notification. */
extern CbkHandleIdType route_ack_handle;

/** @brief Deadline reports since startup, independent of the ACK table. */
extern uint32 route_event_count;
/** @brief One Tx deadline report on the serial host. */
typedef struct
{
    Dem_EventIdType id; /**< Configured event of the reporting route. */
    Dem_EventStatusType
        status; /**< PREFAILED on expiry, PREPASSED on success. */
} route_event;

/** @brief Latest report, valid once route_event_count is positive. */
extern route_event route_last;
/** @brief Previous report, valid after two calls, including same-tick pairs. */
extern route_event route_previous;

#endif /* TEST_ROUTE_ACK_H */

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
/** @brief Last reported event and status, valid after the first report. */
extern Dem_EventIdType route_event_id;
/** @brief Status paired with route_event_id. */
extern Dem_EventStatusType route_event_status;

#endif /* TEST_ROUTE_ACK_H */

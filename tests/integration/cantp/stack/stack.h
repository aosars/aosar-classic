/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file stack.h
 * @brief Application handles for the two IF and five TP loopback routes.
 */
#ifndef TEST_TP_STACK_H
#define TEST_TP_STACK_H

#include "Com_Cfg.h"
#include "Platform_Types.h"

/* Com uses separate PDU domains and one shared signal ID space.
 * Skip both IF routes in each direction. */
enum
{
    CLASSIC = 2,
    FD,
    FIXED,
    NORMAL_FIXED,
    MIXED
};
enum
{
    RX_CLASSIC = 2,
    RX_FD,
    RX_FIXED,
    RX_TAG,
    RX_SHORT,
    RX_FLAG,
    RX_TAIL
};
enum
{
    TX_CLASSIC = COM_RX_SIGNAL_COUNT + 2u,
    TX_FD,
    TX_FIXED,
    TX_TAG,
    TX_SHORT,
    TX_FLAG,
    TX_TAIL
};

/** @brief Unfinished repetition errors since serial test setup. */
extern uint32 tp_stop_count;

#endif /* TEST_TP_STACK_H */

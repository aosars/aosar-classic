/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file stack.h
 * @brief Application handles for the two IF and five TP loopback routes.
 */
#ifndef TEST_TP_STACK_H
#define TEST_TP_STACK_H

#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "Platform_Types.h"

/* Mixed 29 defaults to the last ID in each direction. The cancellation
 * cases vary the Tx binding at build time and rebind Rx at init. */
#define STACK_MIXED_RX_NSDU 65535u
#ifndef STACK_MIXED_TX_NSDU
#define STACK_MIXED_TX_NSDU 65535u
#endif /* !defined(STACK_MIXED_TX_NSDU) */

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

/**
 * @brief Record the PduR delivery and synchronously forward it to Com.
 * @param[in] id Destination Com receive handle.
 * @param[in] result Final reception status.
 */
void stack_record_rx_indication(PduIdType id, Std_ReturnType result);

/**
 * @brief Record the PduR confirmation and synchronously forward it to Com.
 * @param[in] id Source Com transmit handle.
 * @param[in] result Final transmission status.
 */
void stack_record_tx_confirmation(PduIdType id, Std_ReturnType result);

#endif /* TEST_TP_STACK_H */

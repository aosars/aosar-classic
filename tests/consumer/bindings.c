/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file bindings.c
 * @brief Bind the selected ECU declarations to the C99 application.
 */

#include "Com.h"
#include "Com_Cfg.h"
#ifdef COM_USER_CBK_HEADER_FILE
#include COM_USER_CBK_HEADER_FILE
#else
#include "receiver_hooks.h"
#endif /* defined(COM_USER_CBK_HEADER_FILE) */
#ifdef COM_USER_HEADER_INCLUDE
#include COM_USER_HEADER_INCLUDE
#else
#include "receiver_notify.h"
#endif /* defined(COM_USER_HEADER_INCLUDE) */

#include <stddef.h>

#if (COM_RX_CALLOUT_COUNT) > 0u
const Com_RxIpduCalloutType Com_RxIpduCallouts[] = { &receiver_filter };
#endif /* (COM_RX_CALLOUT_COUNT) > 0u */
#if (COM_TX_CALLOUT_COUNT) > 0u
const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &receiver_mark_page };
#endif /* (COM_TX_CALLOUT_COUNT) > 0u */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
const Com_RxAckCallbackType Com_RxAckCallbacks[] = { &receiver_rx_ack };
#endif /* (COM_RX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_RX_INV_CALLBACK_COUNT) > 0u
const Com_RxInvCallbackType Com_RxInvCallbacks[] = { &receiver_invalid };
#endif /* (COM_RX_INV_CALLBACK_COUNT) > 0u */
#if (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u
const Com_RxTimeoutCallbackType Com_RxTimeoutCallbacks[] = {
    &receiver_rx_timeout
};
#endif /* (COM_RX_TIMEOUT_CALLBACK_COUNT) > 0u */
#if (COM_TX_ACK_CALLBACK_COUNT) > 0u
const Com_TxAckCallbackType Com_TxAckCallbacks[] = { &receiver_unexpected,
                                                     &receiver_fd_ack };
#endif /* (COM_TX_ACK_CALLBACK_COUNT) > 0u */
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
const Com_TxTimeoutCallbackType Com_TxTimeoutCallbacks[] = {
    &receiver_unexpected, &receiver_timeout
};
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

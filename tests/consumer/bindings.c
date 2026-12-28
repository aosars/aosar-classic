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

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#include "../support/check_type.h"
#endif /* C11 or later */

#if (COM_RX_CALLOUT_COUNT) > 0u
const Com_RxIpduCalloutType Com_RxIpduCallouts[] = { &receiver_filter };
#endif /* (COM_RX_CALLOUT_COUNT) > 0u */
#if (COM_TX_CALLOUT_COUNT) > 0u
/* MSVC accepts a pointer to a function taking a read-only Tx descriptor
 * in this initializer. Its C11 mode can check the exact prototype. */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
CHECK_TYPE(&receiver_mark_page, Com_TxIpduCalloutType);
#endif /* C11 or later */
const Com_TxIpduCalloutType Com_TxIpduCallouts[] = { &receiver_mark_page };
#endif /* (COM_TX_CALLOUT_COUNT) > 0u */
#if (COM_RX_ACK_CALLBACK_COUNT) > 0u
/* MSVC can also accept an incompatible return type here. */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
CHECK_TYPE(&receiver_rx_ack, Com_RxAckCallbackType);
#endif /* C11 or later */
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

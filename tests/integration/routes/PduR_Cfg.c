/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.c
 * @brief Route to Com with TP I-PDUs first and optional NORMAL I-PDUs last.
 */
#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;
#if (PDUR_RX_ROUTE_COUNT) > 0u
const PduIdType PduR_RxDestinations[2] = { 6u, 5u };
#endif /* (PDUR_RX_ROUTE_COUNT) > 0u */
#if (PDUR_TX_ROUTE_COUNT) > 0u
const PduIdType PduR_TxDestinations[2] = { 1u, 0u };
const PduIdType PduR_TxConfirmations[2] = { 5u, 4u };
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

const PduR_TpRxRouteType PduR_TpRxRoutes[5] = {
    { 1u, FALSE }, { 0u, FALSE }, { 2u, FALSE }, { 3u, FALSE }, { 4u, FALSE }
};
const PduR_TpTxRouteType PduR_TpTxRoutes[4] = { { 0u, TRUE, FALSE },
                                                { 1u, TRUE, FALSE },
                                                { 2u, TRUE, FALSE },
                                                { 3u, TRUE, FALSE } };
const PduIdType PduR_TpTxConfirmations[4] = { 1u, 0u, 2u, 3u };

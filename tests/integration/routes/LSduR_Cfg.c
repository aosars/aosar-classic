/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Cfg.c
 * @brief Keep the TP suffix local to each direction.
 */
#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;
#if (LSDUR_RX_ROUTE_COUNT) > 0u
const PduIdType LSduR_RxDestinations[2] = { 1u, 0u };
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */
#if (LSDUR_TX_ROUTE_COUNT) > 0u
const PduIdType LSduR_TxDestinations[2] = { 1u, 0u };
const PduIdType LSduR_TxConfirmations[2] = { 1u, 0u };
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

/* The eight frame slots rotate independently. CanIf receives at i+1,
 * CanTp sends at i+3 and CanIf confirms at i+5, all modulo eight.
 * A NORMAL prefix affects only the CanIf Tx destination below. */
const PduIdType LSduR_TpRxDestinations[8] = { 7u, 0u, 1u, 2u, 3u, 4u, 5u, 6u };
const PduIdType LSduR_TpTxDestinations[8] = {
#if (LSDUR_TX_ROUTE_COUNT) > 0u
    7u, 8u, 9u, 2u, 3u, 4u, 5u, 6u
#else
    5u, 6u, 7u, 0u, 1u, 2u, 3u, 4u
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */
};
const PduIdType LSduR_TpTxConfirmations[8] = { 3u, 4u, 5u, 6u, 7u, 0u, 1u, 2u };

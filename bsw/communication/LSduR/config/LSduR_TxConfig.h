/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_TxConfig.h
 * @brief Map direct writes to CanIf and confirmations to PduR.
 */

#ifndef LSDUR_TX_CONFIG_H
#define LSDUR_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"

#if (LSDUR_TX_ROUTE_COUNT) > 0u
/** @brief CanIf transmit handles indexed by local source handle. */
extern const PduIdType LSduR_TxDestinations[LSDUR_TX_ROUTE_COUNT];

/** @brief PduR callback handles indexed by local confirmation handle. */
extern const PduIdType LSduR_TxConfirmations[LSDUR_TX_ROUTE_COUNT];
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

#endif /* LSDUR_TX_CONFIG_H */

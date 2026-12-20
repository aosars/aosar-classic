/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file PduR_TxConfig.h
 * @brief Map NORMAL and TP submissions and their independent return paths.
 */

#ifndef PDUR_TX_CONFIG_H
#define PDUR_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "Std_Types.h"
#include "PduR_Cfg.h"

#if defined(PDUR_TP_TX_ROUTE_COUNT) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
/** @brief One pre-compile singlecast TP source after the NORMAL range. */
typedef struct
{
    PduIdType CanTpId; /**< Lower transmit and cancellation handle. */
    boolean Enabled;   /**< Disabled paths never invoke the lower layer. */
    boolean RequiresMetaData; /**< An address must accompany each request. */
} PduR_TpTxRouteType;
extern const PduR_TpTxRouteType PduR_TpTxRoutes[PDUR_TP_TX_ROUTE_COUNT];
/** @brief Local TP callback handle to Com transmit I-PDU. */
extern const PduIdType PduR_TpTxConfirmations[PDUR_TP_TX_ROUTE_COUNT];
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#if (PDUR_TX_ROUTE_COUNT) > 0u
/** @brief LSduR transmit handles indexed by local source handle. */
extern const PduIdType PduR_TxDestinations[PDUR_TX_ROUTE_COUNT];

/** @brief Com callback handles indexed by local confirmation handle. */
extern const PduIdType PduR_TxConfirmations[PDUR_TX_ROUTE_COUNT];
#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/** @brief Pull permission by local source and destination handle. */
extern const boolean PduR_TxPullSources[PDUR_TX_ROUTE_COUNT];
extern const boolean PduR_TxPullDestinations[PDUR_TX_ROUTE_COUNT];
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

#endif /* PDUR_TX_CONFIG_H */

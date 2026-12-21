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
 * @file LSduR_TxConfig.h
 * @brief Map writes to CanIf and confirmations to PduR or CanTp.
 */

#ifndef LSDUR_TX_CONFIG_H
#define LSDUR_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "Std_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"

#if (LSDUR_TX_ROUTE_COUNT) > 0u
/** @brief CanIf transmit handles indexed by local source handle. */
extern const PduIdType LSduR_TxDestinations[LSDUR_TX_ROUTE_COUNT];

/** @brief PduR callback handles indexed by local confirmation handle. */
extern const PduIdType LSduR_TxConfirmations[LSDUR_TX_ROUTE_COUNT];
#if (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
/** @brief Pull permission by local source and destination handle. */
extern const boolean LSduR_TxPullSources[LSDUR_TX_ROUTE_COUNT];
extern const boolean LSduR_TxPullDestinations[LSDUR_TX_ROUTE_COUNT];
#endif /* (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/** @brief Map local CanTp sources to CanIf handles. */
extern const PduIdType LSduR_TpTxDestinations[LSDUR_TP_TX_ROUTE_COUNT];
/** @brief Map the confirmation suffix to CanTp Tx frame handles. */
extern const PduIdType LSduR_TpTxConfirmations[LSDUR_TP_TX_ROUTE_COUNT];
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */

#endif /* LSDUR_TX_CONFIG_H */

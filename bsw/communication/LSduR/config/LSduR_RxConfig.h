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
 * @file LSduR_RxConfig.h
 * @brief Map incoming handles to PduR or CanTp.
 */

#ifndef LSDUR_RX_CONFIG_H
#define LSDUR_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "LSduR_CanTp.h"
#include "Std_Types.h"

#if (LSDUR_RX_ROUTE_COUNT) > 0u
/** @brief PduR input handles indexed by LSduR input handle. */
extern const PduIdType LSduR_RxDestinations[LSDUR_RX_ROUTE_COUNT];
#endif /* (LSDUR_RX_ROUTE_COUNT) > 0u */

/** @brief Number of NORMAL inputs. Zero omits the destination table. */
extern const uint32 LSduR_RxDestinationCount;

#if (LSDUR_TP_RX_ROUTE_COUNT) > 0
/** @brief Map the TP input suffix to CanTp Rx frame handles. */
extern const PduIdType LSduR_TpRxDestinations[LSDUR_TP_RX_ROUTE_COUNT];
#endif /* (LSDUR_TP_RX_ROUTE_COUNT) > 0 */

#endif /* LSDUR_RX_CONFIG_H */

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
 * @file PduR_RxConfig.h
 * @brief Map PduR input handles to Com I-PDU handles.
 */

#ifndef PDUR_RX_CONFIG_H
#define PDUR_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"

#if defined(PDUR_TP_RX_ROUTE_COUNT) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
/** @brief One local CanTp source routed to a single Com destination. */
typedef struct
{
    PduIdType ComId; /**< Destination in the Com receive handle space. */
    boolean RequiresMetaData; /**< Require the SDU address only at start. */
} PduR_TpRxRouteType;

/** @brief Indexed by the PduR callback handle supplied by CanTp. */
extern const PduR_TpRxRouteType PduR_TpRxRoutes[PDUR_TP_RX_ROUTE_COUNT];
#endif /* defined(PDUR_TP_RX_ROUTE_COUNT) && ((PDUR_TP_RX_ROUTE_COUNT) > 0) */

#if (PDUR_RX_ROUTE_COUNT) > 0u
/** @brief Com I-PDU handles indexed by LSduR's PduR input handle. */
extern const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT];
#endif /* (PDUR_RX_ROUTE_COUNT) > 0u */

/** @brief Number of NORMAL inputs. Zero omits the destination table. */
extern const uint32 PduR_RxDestinationCount;

#endif /* PDUR_RX_CONFIG_H */

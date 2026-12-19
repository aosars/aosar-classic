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
 * @file LSduR_NmConfig.h
 * @brief Bind direct BusNm routes independently of Com and PduR.
 */

#ifndef LSDUR_NMCONFIG_H
#define LSDUR_NMCONFIG_H

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "NmStack_Types.h"

/** @brief One bidirectional NM path indexed by its BusNm PDU handle. */
typedef struct
{
    Nm_BusNmType Bus;    /**< Protocol receiving NM callbacks. */
    PduIdType CanIfTxId; /**< CanIf transmit PDU handle. */
} LSduR_NmRouteType;

#if (LSDUR_NM_ROUTE_COUNT) > 0u
/** @brief Order also selects the receive and confirmation callbacks. */
extern const LSduR_NmRouteType LSduR_NmRoutes[LSDUR_NM_ROUTE_COUNT];
#endif /* (LSDUR_NM_ROUTE_COUNT) > 0u */

#endif /* LSDUR_NMCONFIG_H */

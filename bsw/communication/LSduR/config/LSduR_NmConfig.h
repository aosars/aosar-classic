/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_NmConfig.h
 * @brief Bind direct BusNm routes independently of Com and PduR.
 */

#ifndef LSDUR_NMCONFIG_H
#define LSDUR_NMCONFIG_H

#include "ComStack_Types.h"
#include "NmStack_Types.h"

/** @brief One bidirectional NM path indexed by its BusNm PDU handle. */
typedef struct
{
    Nm_BusNmType Bus;    /**< Protocol receiving NM callbacks. */
    PduIdType CanIfTxId; /**< CanIf transmit PDU handle. */
} LSduR_NmRouteType;

/** @brief Order also selects the receive and confirmation callbacks. */
extern const LSduR_NmRouteType LSduR_NmRoutes[];

#endif /* LSDUR_NMCONFIG_H */

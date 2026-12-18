/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_RxConfig.h
 * @brief Map LSduR input handles to PduR input handles.
 */

#ifndef LSDUR_RX_CONFIG_H
#define LSDUR_RX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"

/** @brief PduR input handles indexed by LSduR input handle. */
extern const PduIdType LSduR_RxDestinations[LSDUR_RX_ROUTE_COUNT];

/** @brief Number of entries in LSduR_RxDestinations. */
extern const uint32 LSduR_RxDestinationCount;

#endif /* LSDUR_RX_CONFIG_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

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

/** @brief Com I-PDU handles indexed by PduR input handle. */
extern const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT];

/** @brief Number of entries in PduR_RxDestinations. */
extern const uint32 PduR_RxDestinationCount;

#endif /* PDUR_RX_CONFIG_H */

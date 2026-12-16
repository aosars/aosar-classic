/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_TxConfig.h
 * @brief Map direct writes to LSduR and confirmations to Com.
 */

#ifndef PDUR_TX_CONFIG_H
#define PDUR_TX_CONFIG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "ComStack_Types.h"

/** @brief LSduR transmit handles indexed by local source handle. */
extern const PduIdType PduR_TxDestinations[];

/** @brief Com callback handles indexed by local confirmation handle. */
extern const PduIdType PduR_TxConfirmations[];

#endif /* PDUR_TX_CONFIG_H */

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
 * @file CanSM_NetworkConfig.h
 * @brief Bind controller groups and bus-off policy to ComM channels.
 */

#ifndef CANSM_NETWORKCONFIG_H
#define CANSM_NETWORKCONFIG_H

#include "CanSM_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/* Check the lower bounds against signed zero so a negative period cannot
 * become a large unsigned divisor. The startup configuration must remain
 * an integer constant expression for the compile-time assertion. */
#define CANSM_TIMING_MINIMA_MET(periodMs, retryMs, retryCount) \
    (((periodMs) > 0) && ((retryMs) >= 0) && ((retryCount) >= 0))

/** @brief A CanIf transceiver reference and its CanTrcvPnEnabled setting. */
typedef struct
{
    uint8 Id;          /**< CanIf transceiver handle. */
    boolean PnEnabled; /**< Use partial network wakeup checks. */
} CanSM_TransceiverConfigType;

/** @brief Networks consume consecutive groups in CanSM_ControllerIds. */
typedef struct
{
    NetworkHandleType Handle; /**< Network handle shared with ComM. */
    uint16 ControllerCount;   /**< Entries in CanSM_ControllerIds. */
    const CanSM_TransceiverConfigType *Transceiver; /**< NULL_PTR if absent. */
    uint8 BorCounterL1ToL2;           /**< Retry count selecting L2. */
    uint16 BorTimeL1Ms;               /**< L1 Tx holdoff in ms. */
    uint16 BorTimeL2Ms;               /**< L2 Tx holdoff in ms. */
    uint16 BorTimeTxEnsuredMs;        /**< Timed recovery check in ms. */
    boolean BorTxConfirmationPolling; /**< Check Tx success by polling. */
    uint16 BusOffEvent;               /**< Zero omits the optional Dem event. */
} CanSM_NetworkConfigType;

/* In the unlinked row check, let existing ECU definitions with [] infer
 * their size. A prior bound would make their sizeof assertions tautologies. */
#ifndef AOSAR_COUNT_ROWS
extern const CanSM_NetworkConfigType CanSM_NetworkConfigs[CANSM_NETWORK_COUNT];
extern const uint8 CanSM_ControllerIds[CANSM_CONTROLLER_COUNT];
#endif /* !defined(AOSAR_COUNT_ROWS) */

#endif /* CANSM_NETWORKCONFIG_H */

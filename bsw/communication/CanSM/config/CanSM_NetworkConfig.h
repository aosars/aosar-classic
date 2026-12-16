/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_NetworkConfig.h
 * @brief Bind controller groups and bus-off policy to ComM channels.
 */

#ifndef CANSM_NETWORKCONFIG_H
#define CANSM_NETWORKCONFIG_H

#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Networks consume consecutive groups in CanSM_ControllerIds. */
typedef struct
{
    NetworkHandleType Handle;         /**< Network handle shared with ComM. */
    uint16 ControllerCount;           /**< Entries in CanSM_ControllerIds. */
    uint8 BorCounterL1ToL2;           /**< Retry count selecting L2. */
    uint16 BorTimeL1Ms;               /**< L1 Tx holdoff in ms. */
    uint16 BorTimeL2Ms;               /**< L2 Tx holdoff in ms. */
    uint16 BorTimeTxEnsuredMs;        /**< Timed recovery check in ms. */
    boolean BorTxConfirmationPolling; /**< Check Tx success by polling. */
    uint16 BusOffEvent;               /**< Zero omits the optional Dem event. */
} CanSM_NetworkConfigType;

extern const CanSM_NetworkConfigType CanSM_NetworkConfigs[];
extern const uint8 CanSM_ControllerIds[];

#endif /* CANSM_NETWORKCONFIG_H */

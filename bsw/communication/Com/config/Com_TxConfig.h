/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_TxConfig.h
 * @brief Describe direct transmission and deadline monitoring.
 */

#ifndef COM_TX_CONFIG_H
#define COM_TX_CONFIG_H

#include "Com.h"
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

/** @brief Maximum transmit I-PDU size in bytes for the host subset. */
#define COM_MAX_TX_IPDU_LENGTH 64u

/**
 * @brief Signal update policy for DIRECT mode.
 * @see SWS_Com_00625
 */
typedef enum
{
    COM_PENDING,  /**< Update the field only. */
    COM_TRIGGERED /**< Also request transmission on the next tick. */
} Com_TransferPropertyType;

/** @brief Signal packing and trigger policy. */
typedef struct
{
    Com_SignalConfigType Layout;               /**< Field and initial value. */
    Com_TransferPropertyType TransferProperty; /**< Effect of each update. */
} Com_TxSignalConfigType;

/** @brief One direct I-PDU with precomputed deadlines in scheduler ticks. */
typedef struct
{
    Com_IPduConfigType Layout; /**< Range in Com_TxSignalRefs. */
    PduIdType PduRId;          /**< PduR transmit source handle. */
    uint32 FirstTimeoutTicks;  /**< Initial interval after startup. */
    uint32 TimeoutTicks;       /**< Subsequent interval. @see SWS_Com_00879 */
} Com_TxIPduConfigType;

/** @brief Indexed by the Com transmit confirmation handle. */
extern const Com_TxIPduConfigType Com_TxIPdus[];

/** @brief Application signal handles grouped by transmit I-PDU. */
extern const Com_SignalIdType Com_TxSignalRefs[];

/** @brief Indexed by signal handle minus COM_RX_SIGNAL_COUNT. */
extern const Com_TxSignalConfigType Com_TxSignalConfigs[];

#endif /* COM_TX_CONFIG_H */

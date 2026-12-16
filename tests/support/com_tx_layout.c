/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file com_tx_layout.c
 * @brief Supply valid transmit tables for tests with custom receive layouts.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "Std_Types.h"

const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
    {
        .Layout = { 2u, 0u, 2u },
        .PduRId = 0u,
        .FirstTimeoutTicks = 5u,
        .TimeoutTicks = 3u,
    },
    { .Layout = { 2u, 2u, 2u }, .PduRId = 1u, .FirstTimeoutTicks = 1u }
};

const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = {
    ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,
    ComConf_ComSignal_CommandByte,
    ComConf_ComSignal_LimitValue,
};

#ifdef COM_TX_TIMEOUT_CALLBACK_COUNT
static const Com_TxTimeoutNotificationType pending_timeout = { 0u, 0u };
#endif /* defined(COM_TX_TIMEOUT_CALLBACK_COUNT) */

const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    {
        .Layout = { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u },
        .TransferProperty = COM_PENDING,
#ifdef COM_TX_TIMEOUT_CALLBACK_COUNT
        .TimeoutNotification = &pending_timeout,
#endif /* defined(COM_TX_TIMEOUT_CALLBACK_COUNT) */
    },
    { { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_TRIGGERED, NULL_PTR },
    { { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_PENDING, NULL_PTR },
    { { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_TRIGGERED, NULL_PTR }
};

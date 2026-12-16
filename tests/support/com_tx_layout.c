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

const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
    { .Layout = { 2u, 0u, 2u }, .PduRId = 0u },
    { .Layout = { 2u, 2u, 2u }, .PduRId = 1u }
};

const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = {
    ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,
    ComConf_ComSignal_CommandByte,
    ComConf_ComSignal_LimitValue,
};

const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    { { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_PENDING },
    { { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_TRIGGERED },
    { { 0u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_PENDING },
    { { 8u, 8u, COM_LITTLE_ENDIAN, COM_UINT8, 0u }, COM_TRIGGERED }
};

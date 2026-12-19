/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.c
 * @brief Bind Com receive and transmit handles for the host ECU.
 */

#include "Com_Cfg.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"
#include "config_table.h"

AOSAR_TABLE_CONST Com_RxIPduConfigType AOSAR_TABLE(Com_RxIPdus,
                                                   COM_RX_IPDU_COUNT) = {
    AOSAR_AT(ComConf_ComIPdu_StatusIPdu){
        .Layout = { .Length = 4u, .FirstRef = 0u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    },
    AOSAR_AT(ComConf_ComIPdu_WheelIPdu){
        .Layout = { .Length = 2u, .FirstRef = 1u, .SignalCount = 1u },
        .SignalProcessing = COM_IMMEDIATE,
    }
};

AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_RxSignalRefs,
                                               COM_RX_SIGNAL_COUNT) = {
    ComConf_ComSignal_StatusByte,
    ComConf_ComSignal_WheelByte,
};

AOSAR_TABLE_CONST Com_SignalConfigType AOSAR_TABLE(Com_RxSignalConfigs,
                                                   COM_RX_SIGNAL_COUNT) = {
    AOSAR_AT(ComConf_ComSignal_StatusByte){
        .BitPosition = 0u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    },
    AOSAR_AT(ComConf_ComSignal_WheelByte){
        .BitPosition = 8u,
        .BitSize = 8u,
        .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8,
        .InitialValue = 0u,
    }
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(Com_RxIPdus) ==
                   ((COM_RX_IPDU_COUNT) * sizeof(Com_RxIPdus[0])),
               "Unexpected Com I-PDU count");
_Static_assert(sizeof(Com_RxSignalRefs) ==
                   ((COM_RX_SIGNAL_COUNT) * sizeof(Com_RxSignalRefs[0])),
               "Unexpected Com signal reference count");
_Static_assert(sizeof(Com_RxSignalConfigs) ==
                   ((COM_RX_SIGNAL_COUNT) * sizeof(Com_RxSignalConfigs[0])),
               "Unexpected Com signal count");
#endif /* AOSAR_COUNT_ROWS */
const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;

#if (COM_TX_IPDU_COUNT) > 0u
AOSAR_TABLE_CONST Com_TxIPduConfigType AOSAR_TABLE(Com_TxIPdus,
                                                   COM_TX_IPDU_COUNT) = {
    AOSAR_AT(ComConf_ComIPdu_Command){
        .Layout = { .Length = 3u, .FirstRef = 0u, .SignalCount = 3u },
        .PduRId = PduRConf_PduRSrcPdu_Command,
        .FirstTimeoutTicks = 5u,
        .TimeoutTicks = 3u,
    },
    AOSAR_AT(ComConf_ComIPdu_Limit){
        .Layout = { .Length = 2u, .FirstRef = 3u, .SignalCount = 1u },
        .PduRId = PduRConf_PduRSrcPdu_Limit,
        .FirstTimeoutTicks = 5u,
        .TimeoutTicks = 3u,
    }
};

AOSAR_TABLE_CONST Com_SignalIdType AOSAR_TABLE(Com_TxSignalRefs,
                                               COM_TX_SIGNAL_COUNT) = {
    ComConf_ComSignal_CommandByte,
    ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,
    ComConf_ComSignal_LimitValue,
};

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
/* Both Command signals share a callback but carry distinct user handles. */
static const Com_TxTimeoutNotificationType Com_StateTimeout = { 0u, 0u };
static const Com_TxTimeoutNotificationType Com_ByteTimeout = { 0u, 0xFFFFu };
static const Com_TxTimeoutNotificationType Com_LimitTimeout = { 1u, 0x412u };
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

AOSAR_TABLE_CONST Com_TxSignalConfigType
    AOSAR_TABLE(Com_TxSignalConfigs, COM_TX_SIGNAL_COUNT) = {
    AOSAR_AT(ComConf_ComSignal_CommandState - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 0u, .BitSize = 4u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 1u,
        },
        .TransferProperty = COM_PENDING,
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_StateTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    AOSAR_AT(ComConf_ComSignal_CommandValue - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 4u, .BitSize = 12u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT16, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
    },
    AOSAR_AT(ComConf_ComSignal_CommandByte - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 16u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0x7Eu,
        },
        .TransferProperty = COM_TRIGGERED,
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_ByteTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    AOSAR_AT(ComConf_ComSignal_LimitValue - (COM_RX_SIGNAL_COUNT)) {
        .Layout = {
            .BitPosition = 7u, .BitSize = 16u,
            .Endianness = COM_BIG_ENDIAN,
            .Type = COM_UINT16, .InitialValue = 0u,
        },
        .TransferProperty = COM_TRIGGERED,
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &Com_LimitTimeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    }
};

#ifdef AOSAR_COUNT_ROWS
_Static_assert(sizeof(Com_TxIPdus) ==
                   ((COM_TX_IPDU_COUNT) * sizeof(Com_TxIPdus[0])),
               "Unexpected Com_TxIPdus length");
_Static_assert(sizeof(Com_TxSignalRefs) ==
                   ((COM_TX_SIGNAL_COUNT) * sizeof(Com_TxSignalRefs[0])),
               "Unexpected Com_TxSignalRefs length");
_Static_assert(sizeof(Com_TxSignalConfigs) ==
                   ((COM_TX_SIGNAL_COUNT) * sizeof(Com_TxSignalConfigs[0])),
               "Unexpected Com_TxSignalConfigs length");
#endif /* AOSAR_COUNT_ROWS */
#endif /* (COM_TX_IPDU_COUNT) > 0u */

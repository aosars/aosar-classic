/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file com_tx_layout.c
 * @brief Supply transmit tables for tests with custom receive layouts.
 */

#include "Com.h"
#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_TxConfig.h"
#include "Std_Types.h"

/* Unit tests use valid defaults. The rejection targets select one fault. */
#ifndef TEST_INVALID_TX_FILL
#define TEST_INVALID_TX_FILL STD_OFF
#endif /* !defined(TEST_INVALID_TX_FILL) */
#ifndef TEST_INVALID_TX_TIMEOUT
#define TEST_INVALID_TX_TIMEOUT STD_OFF
#endif /* !defined(TEST_INVALID_TX_TIMEOUT) */
#ifndef TEST_INVALID_TX_PERIOD
#define TEST_INVALID_TX_PERIOD STD_OFF
#endif /* !defined(TEST_INVALID_TX_PERIOD) */
#ifndef TEST_INVALID_TX_TRANSFER
#define TEST_INVALID_TX_TRANSFER STD_OFF
#endif /* !defined(TEST_INVALID_TX_TRANSFER) */
#ifndef TEST_INVALID_TX_SOURCE
#define TEST_INVALID_TX_SOURCE STD_OFF
#endif /* !defined(TEST_INVALID_TX_SOURCE) */

#if (TEST_INVALID_TX_TRANSFER) == STD_ON
/* Zero capacity is valid for PENDING, but offers no value to compare. */
static const Com_ArrayConfigType empty = { 0 };
#endif /* (TEST_INVALID_TX_TRANSFER) == STD_ON */

static const Com_TxModeConfigType silent = { .Mode = COM_NONE };

const Com_TxIPduConfigType Com_TxIPdus[COM_TX_IPDU_COUNT] = {
    {
        .Layout = { 2u, 0u, 2u, COM_NORMAL },
        .PduRId = 0u,
        .ModeTrue = { .Mode = COM_NONE },
        .ClearUpdateBit = COM_CLEAR_ON_TRIGGER_TRANSMIT,
#if (TEST_INVALID_TX_TIMEOUT) == STD_OFF
        .FirstTimeoutTicks = 5u,
#endif /* (TEST_INVALID_TX_TIMEOUT) == STD_OFF */
    },
    {
        .Layout = { 2u, 2u, 2u, COM_NORMAL },
#if (TEST_INVALID_TX_SOURCE) == STD_ON
        /* Both valid frame layouts would share one confirmation path. */
        .PduRId = 0u,
#else
        .PduRId = 1u,
#endif /* (TEST_INVALID_TX_SOURCE) == STD_ON */
#if (TEST_INVALID_TX_FILL) == STD_ON
        .UnusedAreasDefault = 256u,
#else
        .UnusedAreasDefault = 0xFFu,
#endif /* (TEST_INVALID_TX_FILL) == STD_ON */
        .ModeFalse = &silent,
        .FirstTimeoutTicks = 1u,
        .ClearUpdateBit = COM_CLEAR_ON_TRANSMIT,
    }
};

const Com_SignalIdType Com_TxSignalRefs[COM_TX_SIGNAL_COUNT] = {
    ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,
    ComConf_ComSignal_CommandByte,
    ComConf_ComSignal_LimitValue,
};

#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
static const Com_TxTimeoutNotificationType pending_timeout = { 0u, 0u };
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */

const Com_TxSignalConfigType Com_TxSignalConfigs[COM_TX_SIGNAL_COUNT] = {
    {
        .Layout = { 0u, 7u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
        .HasUpdateBit = TRUE,
        .UpdateBitPosition = 7u,
        .TransferProperty = COM_PENDING,
        .TimeoutTicks = 7u,
#if (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u
        .TimeoutNotification = &pending_timeout,
#endif /* (COM_TX_TIMEOUT_CALLBACK_COUNT) > 0u */
    },
    {
        .Layout = { 8u, 8u, COM_LITTLE_ENDIAN, COM_SINT8,
                    (Com_SignalValueType)-128, NULL_PTR },
        .TransferProperty = COM_TRIGGERED,
#if (TEST_INVALID_TX_PERIOD) == STD_ON
        /* The last row exceeds 3600 s by one tick. The first row has
         * already supplied a valid, shorter period for this I-PDU. */
        .TimeoutTicks = 3600001u,
#else
        .TimeoutTicks = 3u,
#endif /* (TEST_INVALID_TX_PERIOD) == STD_ON */
    },
    {
        .Layout = { 0u, 7u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
        .TransferProperty = COM_PENDING,
        .HasUpdateBit = TRUE,
        .UpdateBitPosition = 7u,
    },
    {
#if (TEST_INVALID_TX_TRANSFER) == STD_ON
        .Layout = { 8u, 0u, COM_OPAQUE, COM_UINT8_N, 0u, &empty },
        .TransferProperty = COM_TRIGGERED_ON_CHANGE,
#else
        .Layout = { 8u, 7u, COM_LITTLE_ENDIAN, COM_UINT8, 0u, NULL_PTR },
        .TransferProperty = COM_TRIGGERED,
#endif /* (TEST_INVALID_TX_TRANSFER) == STD_ON */
        .HasUpdateBit = TRUE,
        .UpdateBitPosition = 15u,
    },
};

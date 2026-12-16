/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.c
 * @brief Bind Com receive and transmit handles for the host-three ECU.
 */

#include "Com_Cfg.h"
#include "Com.h"
#include "Com_Config.h"
#include "Com_GroupConfig.h"
#include "ComStack_Types.h"
#include "Com_RxConfig.h"
#include "Com_TxConfig.h"
#include "PduR_Cfg.h"
#include "Std_Types.h"

const Com_IpduGroupConfigType Com_IpduGroups[] = {
    [ComConf_ComIPduGroup_VehicleRx] = { COM_GROUP_RX, 0u, 2u },
    [ComConf_ComIPduGroup_BatteryRx] = { COM_GROUP_RX, 2u, 1u },
    [ComConf_ComIPduGroup_VehicleTx] = { COM_GROUP_TX, 3u, 2u },
    [ComConf_ComIPduGroup_DiagnosticTx] = { COM_GROUP_TX, 5u, 1u },
};

const PduIdType Com_IpduGroupMembers[] = {
    ComConf_ComIPdu_BatteryIPdu, ComConf_ComIPdu_FdTailIPdu,
    ComConf_ComIPdu_BatteryIPdu, ComConf_ComIPdu_Command,
    ComConf_ComIPdu_FdData,      ComConf_ComIPdu_FdData,
};

_Static_assert(sizeof(Com_IpduGroups) ==
                   COM_IPDU_GROUP_COUNT * sizeof(Com_IpduGroups[0]),
               "Unexpected Com I-PDU group count");
_Static_assert(sizeof(Com_IpduGroupMembers) ==
                   COM_IPDU_GROUP_REF_COUNT * sizeof(Com_IpduGroupMembers[0]),
               "Unexpected Com group membership count");

const Com_IPduConfigType Com_RxIPdus[] = {
    [ComConf_ComIPdu_StatusIPdu] = {
        .Length = 4u, .FirstRef = 0u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_WheelIPdu] = {
        .Length = 2u, .FirstRef = 1u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_BatteryIPdu] = {
        .Length = 3u, .FirstRef = 2u, .SignalCount = 3u,
    },
    [ComConf_ComIPdu_FdStatusIPdu] = {
        .Length = 4u, .FirstRef = 5u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_FdTailIPdu] = {
        .Length = 64u, .FirstRef = 6u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_ExtGroupIPdu] = {
        .Length = 1u, .FirstRef = 7u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_ExtWindowIPdu] = {
        .Length = 2u, .FirstRef = 8u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_ExtNodeIPdu] = {
        .Length = 3u, .FirstRef = 9u, .SignalCount = 1u,
    }
};

const Com_SignalIdType Com_RxSignalRefs[] = {
    ComConf_ComSignal_StatusByte,     ComConf_ComSignal_WheelByte,
    ComConf_ComSignal_BatteryVoltage, ComConf_ComSignal_BatteryByte,
    ComConf_ComSignal_BatteryState,   ComConf_ComSignal_FdStatusByte,
    ComConf_ComSignal_FdTailValue,    ComConf_ComSignal_ExtGroupByte,
    ComConf_ComSignal_ExtWindowByte,  ComConf_ComSignal_ExtNodeByte,
};

const Com_SignalConfigType Com_RxSignalConfigs[] = {
    [ComConf_ComSignal_StatusByte] = {
        .BitPosition = 0u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_WheelByte] = {
        .BitPosition = 8u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_BatteryByte] = {
        .BitPosition = 16u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0x42u,
    },
    [ComConf_ComSignal_BatteryState] = {
        .BitPosition = 0u, .BitSize = 4u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_BatteryVoltage] = {
        .BitPosition = 4u, .BitSize = 12u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT16, .InitialValue = 0u,
    },
    [ComConf_ComSignal_FdStatusByte] = {
        .BitPosition = 24u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_FdTailValue] = {
        .BitPosition = 496u, .BitSize = 16u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT16, .InitialValue = 0u,
    },
    [ComConf_ComSignal_ExtGroupByte] = {
        .BitPosition = 0u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_ExtWindowByte] = {
        .BitPosition = 8u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    },
    [ComConf_ComSignal_ExtNodeByte] = {
        .BitPosition = 16u, .BitSize = 8u, .Endianness = COM_LITTLE_ENDIAN,
        .Type = COM_UINT8, .InitialValue = 0u,
    }
};

_Static_assert(sizeof(Com_RxIPdus) ==
                   COM_RX_IPDU_COUNT * sizeof(Com_RxIPdus[0]),
               "Unexpected Com I-PDU count");
_Static_assert(sizeof(Com_RxSignalRefs) ==
                   COM_RX_SIGNAL_COUNT * sizeof(Com_RxSignalRefs[0]),
               "Unexpected Com signal reference count");
_Static_assert(sizeof(Com_RxSignalConfigs) ==
                   COM_RX_SIGNAL_COUNT * sizeof(Com_RxSignalConfigs[0]),
               "Unexpected Com signal count");
const uint32 Com_RxIPduCount = COM_RX_IPDU_COUNT;
const uint32 Com_RxSignalCount = COM_RX_SIGNAL_COUNT;

#if COM_TX_IPDU_COUNT > 0u
const Com_TxIPduConfigType Com_TxIPdus[] = {
    [ComConf_ComIPdu_Command] = {
        .Layout = { .Length = 3u, .FirstRef = 0u, .SignalCount = 3u },
        .PduRId = PduRConf_PduRSrcPdu_Command,
        .FirstTimeoutTicks = 5u,
        .TimeoutTicks = 3u,
    },
    [ComConf_ComIPdu_FdData] = {
        .Layout = { .Length = 64u, .FirstRef = 3u, .SignalCount = 1u },
        .PduRId = PduRConf_PduRSrcPdu_FdData,
        .FirstTimeoutTicks = 5u,
        .TimeoutTicks = 3u,
    }
};

const Com_SignalIdType Com_TxSignalRefs[] = {
    ComConf_ComSignal_CommandByte,
    ComConf_ComSignal_CommandState,
    ComConf_ComSignal_CommandValue,
    ComConf_ComSignal_FdByte,
};

#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
/* Both Command signals share a callback but carry distinct user handles. */
static const Com_TxTimeoutNotificationType Com_StateTimeout = { 0u, 0u };
static const Com_TxTimeoutNotificationType Com_ByteTimeout = { 0u, 0xFFFFu };
static const Com_TxTimeoutNotificationType Com_FdByteTimeout = { 1u, 0x412u };
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */

const Com_TxSignalConfigType Com_TxSignalConfigs[] = {
    [ComConf_ComSignal_CommandState - COM_RX_SIGNAL_COUNT] = {
        .Layout = {
            .BitPosition = 0u, .BitSize = 4u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 1u,
        },
        .TransferProperty = COM_PENDING,
#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
        .TimeoutNotification = &Com_StateTimeout,
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
    },
    [ComConf_ComSignal_CommandValue - COM_RX_SIGNAL_COUNT] = {
        .Layout = {
            .BitPosition = 4u, .BitSize = 12u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT16, .InitialValue = 0u,
        },
        .TransferProperty = COM_PENDING,
    },
    [ComConf_ComSignal_CommandByte - COM_RX_SIGNAL_COUNT] = {
        .Layout = {
            .BitPosition = 16u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0x7Eu,
        },
        .TransferProperty = COM_TRIGGERED,
#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
        .TimeoutNotification = &Com_ByteTimeout,
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
    },
    [ComConf_ComSignal_FdByte - COM_RX_SIGNAL_COUNT] = {
        .Layout = {
            .BitPosition = 504u, .BitSize = 8u,
            .Endianness = COM_LITTLE_ENDIAN,
            .Type = COM_UINT8, .InitialValue = 0u,
        },
        .TransferProperty = COM_TRIGGERED,
#if COM_TX_TIMEOUT_CALLBACK_COUNT > 0u
        .TimeoutNotification = &Com_FdByteTimeout,
#endif /* COM_TX_TIMEOUT_CALLBACK_COUNT > 0u */
    }
};

_Static_assert(sizeof(Com_TxIPdus) ==
                   COM_TX_IPDU_COUNT * sizeof(Com_TxIPdus[0]),
               "Unexpected Com_TxIPdus length");
_Static_assert(sizeof(Com_TxSignalRefs) ==
                   COM_TX_SIGNAL_COUNT * sizeof(Com_TxSignalRefs[0]),
               "Unexpected Com_TxSignalRefs length");
_Static_assert(sizeof(Com_TxSignalConfigs) ==
                   COM_TX_SIGNAL_COUNT * sizeof(Com_TxSignalConfigs[0]),
               "Unexpected Com_TxSignalConfigs length");
#endif /* COM_TX_IPDU_COUNT > 0u */

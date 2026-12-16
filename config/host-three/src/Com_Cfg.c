/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.c
 * @brief Bind Com receive handles for the three-route ECU.
 */

#include "Com_Cfg.h"
#include "Com_Config.h"
#include "Com_RxConfig.h"
#include "Std_Types.h"

const Com_IPduConfigType Com_RxIPdus[] = {
    [ComConf_ComIPdu_StatusIPdu] = {
        .Length = 4u, .FirstRef = 0u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_WheelIPdu] = {
        .Length = 2u, .FirstRef = 1u, .SignalCount = 1u,
    },
    [ComConf_ComIPdu_BatteryIPdu] = {
        .Length = 3u, .FirstRef = 2u, .SignalCount = 3u,
    }
};

const Com_SignalIdType Com_RxSignalRefs[] = {
    ComConf_ComSignal_StatusByte,     ComConf_ComSignal_WheelByte,
    ComConf_ComSignal_BatteryVoltage, ComConf_ComSignal_BatteryByte,
    ComConf_ComSignal_BatteryState,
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

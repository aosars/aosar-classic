/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.c
 * @brief Bind CanIf receive handles for the three-route ECU.
 */

#include "CanIf_Cfg.h"
#include "CanIf_RxConfig.h"
#include "LSduR_Cfg.h"
#include "Std_Types.h"

const CanIf_RxPduConfigType CanIf_RxPdus[] = {
    [CanIfConf_CanIfRxPduCfg_VehicleStatus] = {
        .Hrh = 0u,
        .CanId = 0x123u,
        .MinLength = 4u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_VehicleStatus,
    },
    [CanIfConf_CanIfRxPduCfg_WheelData] = {
        .Hrh = 0u,
        .CanId = 0x456u,
        .MinLength = 2u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_WheelData,
    },
    [CanIfConf_CanIfRxPduCfg_BatteryData] = {
        .Hrh = 0u,
        .CanId = 0x777u,
        .MinLength = 3u,
        .LSduRId = LSduRConf_LSduRPathSourcePdu_BatteryData,
    }
};

_Static_assert(sizeof(CanIf_RxPdus) ==
                   CANIF_RX_PDU_COUNT * sizeof(CanIf_RxPdus[0]),
               "Unexpected CanIf table length");
const uint32 CanIf_RxPduCount = CANIF_RX_PDU_COUNT;

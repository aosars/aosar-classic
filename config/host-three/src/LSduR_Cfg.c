/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Cfg.c
 * @brief Bind LSduR receive handles for the three-route ECU.
 */

#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "PduR_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const PduIdType LSduR_RxDestinations[] = {
    [LSduRConf_LSduRPathSourcePdu_VehicleStatus] =
        PduRConf_PduRSrcPdu_StatusRoute,
    [LSduRConf_LSduRPathSourcePdu_WheelData] = PduRConf_PduRSrcPdu_MotionRoute,
    [LSduRConf_LSduRPathSourcePdu_BatteryData] =
        PduRConf_PduRSrcPdu_BatteryRoute,
};

_Static_assert(sizeof(LSduR_RxDestinations) ==
                   LSDUR_RX_ROUTE_COUNT * sizeof(LSduR_RxDestinations[0]),
               "Unexpected LSduR table length");
const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;

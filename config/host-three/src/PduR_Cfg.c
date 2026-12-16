/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.c
 * @brief Bind PduR receive handles for the three-route ECU.
 */

#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const PduIdType PduR_RxDestinations[] = {
    [PduRConf_PduRSrcPdu_MotionRoute] = ComConf_ComIPdu_WheelIPdu,
    [PduRConf_PduRSrcPdu_StatusRoute] = ComConf_ComIPdu_StatusIPdu,
    [PduRConf_PduRSrcPdu_BatteryRoute] = ComConf_ComIPdu_BatteryIPdu,
};

_Static_assert(sizeof(PduR_RxDestinations) ==
                   PDUR_RX_ROUTE_COUNT * sizeof(PduR_RxDestinations[0]),
               "Unexpected PduR table length");
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;

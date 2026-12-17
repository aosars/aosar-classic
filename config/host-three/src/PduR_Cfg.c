/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.c
 * @brief Bind PduR receive and transmit handles for the host-three ECU.
 */

#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "LSduR_Cfg.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const PduIdType PduR_RxDestinations[] = {
    [PduRConf_PduRSrcPdu_MotionRoute] = ComConf_ComIPdu_WheelIPdu,
    [PduRConf_PduRSrcPdu_StatusRoute] = ComConf_ComIPdu_StatusIPdu,
    [PduRConf_PduRSrcPdu_BatteryRoute] = ComConf_ComIPdu_BatteryIPdu,
    [PduRConf_PduRSrcPdu_FdStatusRoute] = ComConf_ComIPdu_FdStatusIPdu,
    [PduRConf_PduRSrcPdu_FdTailRoute] = ComConf_ComIPdu_FdTailIPdu,
    [PduRConf_PduRSrcPdu_ExtGroupRoute] = ComConf_ComIPdu_ExtGroupIPdu,
    [PduRConf_PduRSrcPdu_ExtWindowRoute] = ComConf_ComIPdu_ExtWindowIPdu,
    [PduRConf_PduRSrcPdu_ExtNodeRoute] = ComConf_ComIPdu_ExtNodeIPdu,
    [PduRConf_PduRSrcPdu_FdStreamRoute] = ComConf_ComIPdu_FdStreamIPdu,
    [PduRConf_PduRSrcPdu_FdPageRoute] = ComConf_ComIPdu_FdPageIPdu,
};

_Static_assert(sizeof(PduR_RxDestinations) ==
                   PDUR_RX_ROUTE_COUNT * sizeof(PduR_RxDestinations[0]),
               "Unexpected PduR table length");
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;

#if PDUR_TX_ROUTE_COUNT > 0u
const PduIdType PduR_TxDestinations[] = {
    [PduRConf_PduRSrcPdu_Command] = LSduRConf_LSduRPathSourcePdu_Command,
    [PduRConf_PduRSrcPdu_FdData] = LSduRConf_LSduRPathSourcePdu_FdData,
    [PduRConf_PduRSrcPdu_FdStream] = LSduRConf_LSduRPathSourcePdu_FdStream,
    [PduRConf_PduRSrcPdu_FdPage] = LSduRConf_LSduRPathSourcePdu_FdPage,
};

const PduIdType PduR_TxConfirmations[] = {
    [PduRConf_PduRDestPdu_Command] = ComConf_ComIPdu_Command,
    [PduRConf_PduRDestPdu_FdData] = ComConf_ComIPdu_FdData,
    [PduRConf_PduRDestPdu_FdStream] = ComConf_ComIPdu_FdStreamTx,
    [PduRConf_PduRDestPdu_FdPage] = ComConf_ComIPdu_FdPageTx,
};

_Static_assert(sizeof(PduR_TxDestinations) ==
                   PDUR_TX_ROUTE_COUNT * sizeof(PduR_TxDestinations[0]),
               "Unexpected PduR_TxDestinations length");
_Static_assert(sizeof(PduR_TxConfirmations) ==
                   PDUR_TX_ROUTE_COUNT * sizeof(PduR_TxConfirmations[0]),
               "Unexpected PduR_TxConfirmations length");
#endif /* PDUR_TX_ROUTE_COUNT > 0u */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Cfg.c
 * @brief Bind LSduR receive and transmit handles for the host ECU.
 */

#include "LSduR_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_TxConfig.h"
#include "CanIf_Cfg.h"
#include "PduR_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const PduIdType LSduR_RxDestinations[] = {
    [LSduRConf_LSduRPathSourcePdu_VehicleStatus] =
        PduRConf_PduRSrcPdu_StatusRoute,
    [LSduRConf_LSduRPathSourcePdu_WheelData] = PduRConf_PduRSrcPdu_MotionRoute,
};

_Static_assert(sizeof(LSduR_RxDestinations) ==
                   LSDUR_RX_ROUTE_COUNT * sizeof(LSduR_RxDestinations[0]),
               "Unexpected LSduR table length");
const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;

#if LSDUR_TX_ROUTE_COUNT > 0u
const PduIdType LSduR_TxDestinations[] = {
    [LSduRConf_LSduRPathSourcePdu_Command] = CanIfConf_CanIfTxPduCfg_Command,
    [LSduRConf_LSduRPathSourcePdu_Limit] = CanIfConf_CanIfTxPduCfg_Limit,
};

const PduIdType LSduR_TxConfirmations[] = {
    [LSduRConf_LSduRPathDestinationPdu_Command] = PduRConf_PduRDestPdu_Command,
    [LSduRConf_LSduRPathDestinationPdu_Limit] = PduRConf_PduRDestPdu_Limit,
};

_Static_assert(sizeof(LSduR_TxDestinations) ==
                   LSDUR_TX_ROUTE_COUNT * sizeof(LSduR_TxDestinations[0]),
               "Unexpected LSduR_TxDestinations length");
_Static_assert(sizeof(LSduR_TxConfirmations) ==
                   LSDUR_TX_ROUTE_COUNT * sizeof(LSduR_TxConfirmations[0]),
               "Unexpected LSduR_TxConfirmations length");
#endif /* LSDUR_TX_ROUTE_COUNT > 0u */

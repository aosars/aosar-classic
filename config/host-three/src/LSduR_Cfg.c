/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Cfg.c
 * @brief Bind LSduR receive and transmit handles for the host-three ECU.
 */

#include "LSduR_Cfg.h"
#include "Nm_Cfg.h"
#include "LSduR_RxConfig.h"
#include "LSduR_NmConfig.h"
#include "NmStack_Types.h"
#include "LSduR_TxConfig.h"
#include "CanIf_Cfg.h"
#include "PduR_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"

const PduIdType LSduR_RxDestinations[] = {
    [LSduRConf_LSduRPathSourcePdu_VehicleStatus] =
        PduRConf_PduRSrcPdu_StatusRoute,
    [LSduRConf_LSduRPathSourcePdu_WheelData] = PduRConf_PduRSrcPdu_MotionRoute,
    [LSduRConf_LSduRPathSourcePdu_BatteryData] =
        PduRConf_PduRSrcPdu_BatteryRoute,
    [LSduRConf_LSduRPathSourcePdu_FdStatus] = PduRConf_PduRSrcPdu_FdStatusRoute,
    [LSduRConf_LSduRPathSourcePdu_FdTail] = PduRConf_PduRSrcPdu_FdTailRoute,
    [LSduRConf_LSduRPathSourcePdu_ExtGroup] = PduRConf_PduRSrcPdu_ExtGroupRoute,
    [LSduRConf_LSduRPathSourcePdu_ExtWindow] =
        PduRConf_PduRSrcPdu_ExtWindowRoute,
    [LSduRConf_LSduRPathSourcePdu_ExtNode] = PduRConf_PduRSrcPdu_ExtNodeRoute,
    [LSduRConf_LSduRPathSourcePdu_FdStreamRx] =
        PduRConf_PduRSrcPdu_FdStreamRoute,
    [LSduRConf_LSduRPathSourcePdu_FdPageRx] = PduRConf_PduRSrcPdu_FdPageRoute,
};

_Static_assert(sizeof(LSduR_RxDestinations) ==
                   LSDUR_RX_ROUTE_COUNT * sizeof(LSduR_RxDestinations[0]),
               "Unexpected LSduR table length");
const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;

#if LSDUR_TX_ROUTE_COUNT > 0u
const PduIdType LSduR_TxDestinations[] = {
    [LSduRConf_LSduRPathSourcePdu_Command] = CanIfConf_CanIfTxPduCfg_Command,
    [LSduRConf_LSduRPathSourcePdu_FdData] = CanIfConf_CanIfTxPduCfg_FdData,
    [LSduRConf_LSduRPathSourcePdu_FdStream] = CanIfConf_CanIfTxPduCfg_FdStream,
    [LSduRConf_LSduRPathSourcePdu_FdPage] = CanIfConf_CanIfTxPduCfg_FdPage,
};

const PduIdType LSduR_TxConfirmations[] = {
    [LSduRConf_LSduRPathDestinationPdu_Command] = PduRConf_PduRDestPdu_Command,
    [LSduRConf_LSduRPathDestinationPdu_FdData] = PduRConf_PduRDestPdu_FdData,
    [LSduRConf_LSduRPathDestinationPdu_FdStream] =
        PduRConf_PduRDestPdu_FdStream,
    [LSduRConf_LSduRPathDestinationPdu_FdPage] = PduRConf_PduRDestPdu_FdPage,
};

_Static_assert(sizeof(LSduR_TxDestinations) ==
                   LSDUR_TX_ROUTE_COUNT * sizeof(LSduR_TxDestinations[0]),
               "Unexpected LSduR_TxDestinations length");
_Static_assert(sizeof(LSduR_TxConfirmations) ==
                   LSDUR_TX_ROUTE_COUNT * sizeof(LSduR_TxConfirmations[0]),
               "Unexpected LSduR_TxConfirmations length");
#endif /* LSDUR_TX_ROUTE_COUNT > 0u */

const LSduR_NmRouteType LSduR_NmRoutes[] = {
    [NM_PDU_BODY] = { NM_BUSNM_CANNM, CanIfConf_CanIfTxPduCfg_BodyNm },
    [NM_PDU_LEGACY] = { NM_BUSNM_GENERICNM, CanIfConf_CanIfTxPduCfg_LegacyNm }
};
_Static_assert(sizeof(LSduR_NmRoutes) / sizeof(LSduR_NmRoutes[0]) ==
                   LSDUR_NM_ROUTE_COUNT,
               "Unexpected number of NM paths");

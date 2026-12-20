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
#include "route_table.h"
#include "TxProvision.h"

#define LSDUR_RX_DESTINATIONS(ROW) \
    ROW(LSduRConf_LSduRPathSourcePdu_VehicleStatus, \
        PduRConf_PduRSrcPdu_StatusRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_WheelData, \
        PduRConf_PduRSrcPdu_MotionRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_BatteryData, \
        PduRConf_PduRSrcPdu_BatteryRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdStatus, \
        PduRConf_PduRSrcPdu_FdStatusRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdTail, PduRConf_PduRSrcPdu_FdTailRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_ExtGroup, \
        PduRConf_PduRSrcPdu_ExtGroupRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_ExtWindow, \
        PduRConf_PduRSrcPdu_ExtWindowRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_ExtNode, \
        PduRConf_PduRSrcPdu_ExtNodeRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdStreamRx, \
        PduRConf_PduRSrcPdu_FdStreamRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdPageRx, PduRConf_PduRSrcPdu_FdPageRoute)

const PduIdType LSduR_RxDestinations[LSDUR_RX_ROUTE_COUNT] = {
    LSDUR_RX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_RX_DESTINATIONS,
                                     LSDUR_RX_ROUTE_COUNT),
               "Incomplete LSduR_RxDestinations");
const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;

#if (LSDUR_TX_ROUTE_COUNT) > 0u
#define LSDUR_TX_DESTINATIONS(ROW) \
    ROW(LSduRConf_LSduRPathSourcePdu_Command, CanIfConf_CanIfTxPduCfg_Command, \
        HOST_PULL_COMMAND) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdData, CanIfConf_CanIfTxPduCfg_FdData, \
        HOST_PULL_DATA) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdStream, \
        CanIfConf_CanIfTxPduCfg_FdStream, HOST_PULL_FD) \
    ROW(LSduRConf_LSduRPathSourcePdu_FdPage, CanIfConf_CanIfTxPduCfg_FdPage, \
        HOST_PULL_FD)

const PduIdType LSduR_TxDestinations[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_DESTINATIONS(AOSAR_TX_ENTRY)
};

#define LSDUR_TX_CONFIRMATIONS(ROW) \
    ROW(LSduRConf_LSduRPathDestinationPdu_Command, \
        PduRConf_PduRDestPdu_Command, HOST_PULL_COMMAND) \
    ROW(LSduRConf_LSduRPathDestinationPdu_FdData, PduRConf_PduRDestPdu_FdData, \
        HOST_PULL_DATA) \
    ROW(LSduRConf_LSduRPathDestinationPdu_FdStream, \
        PduRConf_PduRDestPdu_FdStream, HOST_PULL_FD) \
    ROW(LSduRConf_LSduRPathDestinationPdu_FdPage, PduRConf_PduRDestPdu_FdPage, \
        HOST_PULL_FD)

const PduIdType LSduR_TxConfirmations[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_CONFIRMATIONS(AOSAR_TX_ENTRY)
};

#if (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
const boolean LSduR_TxPullSources[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_DESTINATIONS(AOSAR_TX_PULL)
};
const boolean LSduR_TxPullDestinations[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_CONFIRMATIONS(AOSAR_TX_PULL)
};
#endif /* (LSDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_TX_DESTINATIONS,
                                     LSDUR_TX_ROUTE_COUNT),
               "Incomplete LSduR_TxDestinations");
_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_TX_CONFIRMATIONS,
                                     LSDUR_TX_ROUTE_COUNT),
               "Incomplete LSduR_TxConfirmations");
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

#define LSDUR_NM_ROUTES(ROW) \
    ROW(NM_PDU_BODY, NM_BUSNM_CANNM, CanIfConf_CanIfTxPduCfg_BodyNm) \
    ROW(NM_PDU_LEGACY, NM_BUSNM_GENERICNM, CanIfConf_CanIfTxPduCfg_LegacyNm)

#define LSDUR_NM_ENTRY(source, bus, destination) \
    [(source)] = { (bus), (destination) },
const LSduR_NmRouteType LSduR_NmRoutes[LSDUR_NM_ROUTE_COUNT] = {
    LSDUR_NM_ROUTES(LSDUR_NM_ENTRY)
};
_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_NM_ROUTES, LSDUR_NM_ROUTE_COUNT),
               "Incomplete LSduR_NmRoutes");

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
#include "route_table.h"
#include "TxProvision.h"

#define PDUR_RX_DESTINATIONS(ROW) \
    ROW(PduRConf_PduRSrcPdu_MotionRoute, ComConf_ComIPdu_WheelIPdu) \
    ROW(PduRConf_PduRSrcPdu_StatusRoute, ComConf_ComIPdu_StatusIPdu) \
    ROW(PduRConf_PduRSrcPdu_BatteryRoute, ComConf_ComIPdu_BatteryIPdu) \
    ROW(PduRConf_PduRSrcPdu_FdStatusRoute, ComConf_ComIPdu_FdStatusIPdu) \
    ROW(PduRConf_PduRSrcPdu_FdTailRoute, ComConf_ComIPdu_FdTailIPdu) \
    ROW(PduRConf_PduRSrcPdu_ExtGroupRoute, ComConf_ComIPdu_ExtGroupIPdu) \
    ROW(PduRConf_PduRSrcPdu_ExtWindowRoute, ComConf_ComIPdu_ExtWindowIPdu) \
    ROW(PduRConf_PduRSrcPdu_ExtNodeRoute, ComConf_ComIPdu_ExtNodeIPdu) \
    ROW(PduRConf_PduRSrcPdu_FdStreamRoute, ComConf_ComIPdu_FdStreamIPdu) \
    ROW(PduRConf_PduRSrcPdu_FdPageRoute, ComConf_ComIPdu_FdPageIPdu)

const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT] = {
    PDUR_RX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_RX_DESTINATIONS, PDUR_RX_ROUTE_COUNT),
               "Incomplete PduR_RxDestinations");
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;

#if (PDUR_TX_ROUTE_COUNT) > 0u
#define PDUR_TX_DESTINATIONS(ROW) \
    ROW(PduRConf_PduRSrcPdu_Command, LSduRConf_LSduRPathSourcePdu_Command, \
        HOST_PULL_COMMAND) \
    ROW(PduRConf_PduRSrcPdu_FdData, LSduRConf_LSduRPathSourcePdu_FdData, \
        HOST_PULL_DATA) \
    ROW(PduRConf_PduRSrcPdu_FdStream, LSduRConf_LSduRPathSourcePdu_FdStream, \
        HOST_PULL_FD) \
    ROW(PduRConf_PduRSrcPdu_FdPage, LSduRConf_LSduRPathSourcePdu_FdPage, \
        HOST_PULL_FD)

const PduIdType PduR_TxDestinations[PDUR_TX_ROUTE_COUNT] = {
    PDUR_TX_DESTINATIONS(AOSAR_TX_ENTRY)
};

#define PDUR_TX_CONFIRMATIONS(ROW) \
    ROW(PduRConf_PduRDestPdu_Command, ComConf_ComIPdu_Command, \
        HOST_PULL_COMMAND) \
    ROW(PduRConf_PduRDestPdu_FdData, ComConf_ComIPdu_FdData, HOST_PULL_DATA) \
    ROW(PduRConf_PduRDestPdu_FdStream, ComConf_ComIPdu_FdStreamTx, \
        HOST_PULL_FD) \
    ROW(PduRConf_PduRDestPdu_FdPage, ComConf_ComIPdu_FdPageTx, HOST_PULL_FD)

const PduIdType PduR_TxConfirmations[PDUR_TX_ROUTE_COUNT] = {
    PDUR_TX_CONFIRMATIONS(AOSAR_TX_ENTRY)
};

#if (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON
const boolean PduR_TxPullSources[PDUR_TX_ROUTE_COUNT] = { PDUR_TX_DESTINATIONS(
    AOSAR_TX_PULL) };
const boolean PduR_TxPullDestinations[PDUR_TX_ROUTE_COUNT] = {
    PDUR_TX_CONFIRMATIONS(AOSAR_TX_PULL)
};
#endif /* (PDUR_TRIGGER_TRANSMIT_SUPPORT) == STD_ON */

_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_TX_DESTINATIONS, PDUR_TX_ROUTE_COUNT),
               "Incomplete PduR_TxDestinations");
_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_TX_CONFIRMATIONS,
                                     PDUR_TX_ROUTE_COUNT),
               "Incomplete PduR_TxConfirmations");
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

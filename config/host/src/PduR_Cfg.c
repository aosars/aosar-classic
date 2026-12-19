/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.c
 * @brief Bind PduR receive and transmit handles for the host ECU.
 */

#include "PduR_Cfg.h"
#include "PduR_RxConfig.h"
#include "PduR_TxConfig.h"
#include "LSduR_Cfg.h"
#include "Com_Cfg.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "route_table.h"

#define PDUR_RX_DESTINATIONS(ROW) \
    ROW(PduRConf_PduRSrcPdu_MotionRoute, ComConf_ComIPdu_WheelIPdu) \
    ROW(PduRConf_PduRSrcPdu_StatusRoute, ComConf_ComIPdu_StatusIPdu)

const PduIdType PduR_RxDestinations[PDUR_RX_ROUTE_COUNT] = {
    PDUR_RX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_RX_DESTINATIONS, PDUR_RX_ROUTE_COUNT),
               "Incomplete PduR_RxDestinations");
const uint32 PduR_RxDestinationCount = PDUR_RX_ROUTE_COUNT;

#if (PDUR_TX_ROUTE_COUNT) > 0u
#define PDUR_TX_DESTINATIONS(ROW) \
    ROW(PduRConf_PduRSrcPdu_Command, LSduRConf_LSduRPathSourcePdu_Command) \
    ROW(PduRConf_PduRSrcPdu_Limit, LSduRConf_LSduRPathSourcePdu_Limit)

const PduIdType PduR_TxDestinations[PDUR_TX_ROUTE_COUNT] = {
    PDUR_TX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

#define PDUR_TX_CONFIRMATIONS(ROW) \
    ROW(PduRConf_PduRDestPdu_Command, ComConf_ComIPdu_Command) \
    ROW(PduRConf_PduRDestPdu_Limit, ComConf_ComIPdu_Limit)

const PduIdType PduR_TxConfirmations[PDUR_TX_ROUTE_COUNT] = {
    PDUR_TX_CONFIRMATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_TX_DESTINATIONS, PDUR_TX_ROUTE_COUNT),
               "Incomplete PduR_TxDestinations");
_Static_assert(AOSAR_ROUTES_COMPLETE(PDUR_TX_CONFIRMATIONS,
                                     PDUR_TX_ROUTE_COUNT),
               "Incomplete PduR_TxConfirmations");
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */

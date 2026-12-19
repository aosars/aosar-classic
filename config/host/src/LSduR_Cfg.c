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
#include "route_table.h"

#define LSDUR_RX_DESTINATIONS(ROW) \
    ROW(LSduRConf_LSduRPathSourcePdu_VehicleStatus, \
        PduRConf_PduRSrcPdu_StatusRoute) \
    ROW(LSduRConf_LSduRPathSourcePdu_WheelData, PduRConf_PduRSrcPdu_MotionRoute)

const PduIdType LSduR_RxDestinations[LSDUR_RX_ROUTE_COUNT] = {
    LSDUR_RX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_RX_DESTINATIONS,
                                     LSDUR_RX_ROUTE_COUNT),
               "Incomplete LSduR_RxDestinations");
const uint32 LSduR_RxDestinationCount = LSDUR_RX_ROUTE_COUNT;

#if (LSDUR_TX_ROUTE_COUNT) > 0u
#define LSDUR_TX_DESTINATIONS(ROW) \
    ROW(LSduRConf_LSduRPathSourcePdu_Command, CanIfConf_CanIfTxPduCfg_Command) \
    ROW(LSduRConf_LSduRPathSourcePdu_Limit, CanIfConf_CanIfTxPduCfg_Limit)

const PduIdType LSduR_TxDestinations[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_DESTINATIONS(AOSAR_ROUTE_ENTRY)
};

#define LSDUR_TX_CONFIRMATIONS(ROW) \
    ROW(LSduRConf_LSduRPathDestinationPdu_Command, \
        PduRConf_PduRDestPdu_Command) \
    ROW(LSduRConf_LSduRPathDestinationPdu_Limit, PduRConf_PduRDestPdu_Limit)

const PduIdType LSduR_TxConfirmations[LSDUR_TX_ROUTE_COUNT] = {
    LSDUR_TX_CONFIRMATIONS(AOSAR_ROUTE_ENTRY)
};

_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_TX_DESTINATIONS,
                                     LSDUR_TX_ROUTE_COUNT),
               "Incomplete LSduR_TxDestinations");
_Static_assert(AOSAR_ROUTES_COMPLETE(LSDUR_TX_CONFIRMATIONS,
                                     LSDUR_TX_ROUTE_COUNT),
               "Incomplete LSduR_TxConfirmations");
#endif /* (LSDUR_TX_ROUTE_COUNT) > 0u */

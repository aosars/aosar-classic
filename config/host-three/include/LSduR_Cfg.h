/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file LSduR_Cfg.h
 * @brief Define LSduR pre-compile settings for the host-three ECU.
 */

#ifndef LSDUR_CFG_H
#define LSDUR_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enable the CAN_ID_32 transmit profile. */
#ifndef LSDUR_META_DATA_SUPPORT
#define LSDUR_META_DATA_SUPPORT STD_ON
#endif /* !defined(LSDUR_META_DATA_SUPPORT) */

/** @brief Development reports are off by default. */
#ifndef LSDUR_DEV_ERROR_DETECT
#define LSDUR_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(LSDUR_DEV_ERROR_DETECT) */

/** @brief Additional direct BusNm paths following the PduR handles. */
#define LSDUR_NM_ROUTE_COUNT 2u

/** @brief LSduR inputs selected by CanIf. */
#define LSDUR_RX_ROUTE_COUNT                       10u
#define LSduRConf_LSduRPathSourcePdu_VehicleStatus 1u
#define LSduRConf_LSduRPathSourcePdu_WheelData     2u
#define LSduRConf_LSduRPathSourcePdu_BatteryData   0u
#define LSduRConf_LSduRPathSourcePdu_FdStatus      4u
#define LSduRConf_LSduRPathSourcePdu_FdTail        3u
#define LSduRConf_LSduRPathSourcePdu_ExtGroup      5u
#define LSduRConf_LSduRPathSourcePdu_ExtWindow     6u
#define LSduRConf_LSduRPathSourcePdu_ExtNode       7u
#define LSduRConf_LSduRPathSourcePdu_FdStreamRx    8u
#define LSduRConf_LSduRPathSourcePdu_FdPageRx      9u

/** @brief Direct transmit routes and local confirmation handles. */
#define LSDUR_TX_ROUTE_COUNT                       4u
#define LSduRConf_LSduRPathSourcePdu_Command       0u
#define LSduRConf_LSduRPathSourcePdu_FdData        1u
#define LSduRConf_LSduRPathSourcePdu_FdStream      2u
#define LSduRConf_LSduRPathSourcePdu_FdPage        3u
#define LSduRConf_LSduRPathDestinationPdu_Command  1u
#define LSduRConf_LSduRPathDestinationPdu_FdData   0u
#define LSduRConf_LSduRPathDestinationPdu_FdStream 2u
#define LSduRConf_LSduRPathDestinationPdu_FdPage   3u

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef LSDUR_TRIGGER_TRANSMIT_SUPPORT
#define LSDUR_TRIGGER_TRANSMIT_SUPPORT STD_ON
#endif /* !defined(LSDUR_TRIGGER_TRANSMIT_SUPPORT) */
#define LSDUR_TX_PARTITION 0u

#endif /* LSDUR_CFG_H */

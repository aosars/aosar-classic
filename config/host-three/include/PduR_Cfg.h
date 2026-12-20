/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.h
 * @brief Define PduR pre-compile settings for the host-three ECU.
 */

#ifndef PDUR_CFG_H
#define PDUR_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enable the CAN_ID_32 transmit profile. */
#ifndef PDUR_META_DATA_SUPPORT
#define PDUR_META_DATA_SUPPORT STD_ON
#endif /* !defined(PDUR_META_DATA_SUPPORT) */

/** @brief Development reports are off by default. */
#ifndef PDUR_DEV_ERROR_DETECT
#define PDUR_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(PDUR_DEV_ERROR_DETECT) */

/** @brief PduR inputs selected by LSduR. */
#define PDUR_RX_ROUTE_COUNT                10u
#define PduRConf_PduRSrcPdu_MotionRoute    1u
#define PduRConf_PduRSrcPdu_StatusRoute    0u
#define PduRConf_PduRSrcPdu_BatteryRoute   2u
#define PduRConf_PduRSrcPdu_FdStatusRoute  3u
#define PduRConf_PduRSrcPdu_FdTailRoute    4u
#define PduRConf_PduRSrcPdu_ExtGroupRoute  5u
#define PduRConf_PduRSrcPdu_ExtWindowRoute 6u
#define PduRConf_PduRSrcPdu_ExtNodeRoute   7u
#define PduRConf_PduRSrcPdu_FdStreamRoute  8u
#define PduRConf_PduRSrcPdu_FdPageRoute    9u

/** @brief Direct transmit routes and local confirmation handles. */
#define PDUR_TX_ROUTE_COUNT           4u
#define PduRConf_PduRSrcPdu_Command   0u
#define PduRConf_PduRSrcPdu_FdData    1u
#define PduRConf_PduRSrcPdu_FdStream  2u
#define PduRConf_PduRSrcPdu_FdPage    3u
#define PduRConf_PduRDestPdu_Command  3u
#define PduRConf_PduRDestPdu_FdData   2u
#define PduRConf_PduRDestPdu_FdStream 0u
#define PduRConf_PduRDestPdu_FdPage   1u

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef PDUR_TRIGGER_TRANSMIT_SUPPORT
#define PDUR_TRIGGER_TRANSMIT_SUPPORT STD_ON
#endif /* !defined(PDUR_TRIGGER_TRANSMIT_SUPPORT) */
#define PDUR_TX_PARTITION 0u

#endif /* PDUR_CFG_H */

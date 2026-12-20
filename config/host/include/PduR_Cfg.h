/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.h
 * @brief Define PduR pre-compile settings for the host ECU.
 */

#ifndef PDUR_CFG_H
#define PDUR_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enable the CAN_ID_32 transmit profile. */
#ifndef PDUR_META_DATA_SUPPORT
#define PDUR_META_DATA_SUPPORT STD_OFF
#endif /* !defined(PDUR_META_DATA_SUPPORT) */

/** @brief Development reports are off by default. */
#ifndef PDUR_DEV_ERROR_DETECT
#define PDUR_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(PDUR_DEV_ERROR_DETECT) */

/** @brief PduR inputs selected by LSduR. */
#define PDUR_RX_ROUTE_COUNT             2u
#define PduRConf_PduRSrcPdu_MotionRoute 0u
#define PduRConf_PduRSrcPdu_StatusRoute 1u

/** @brief Direct transmit routes and local confirmation handles. */
#define PDUR_TX_ROUTE_COUNT          2u
#define PduRConf_PduRSrcPdu_Command  1u
#define PduRConf_PduRSrcPdu_Limit    0u
#define PduRConf_PduRDestPdu_Command 0u
#define PduRConf_PduRDestPdu_Limit   1u

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef PDUR_TRIGGER_TRANSMIT_SUPPORT
#define PDUR_TRIGGER_TRANSMIT_SUPPORT STD_OFF
#endif /* !defined(PDUR_TRIGGER_TRANSMIT_SUPPORT) */
#define PDUR_TX_PARTITION 0u

#endif /* PDUR_CFG_H */

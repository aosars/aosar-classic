/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.h
 * @brief Define CanIf pre-compile settings for the three-route ECU.
 */

#ifndef CANIF_CFG_H
#define CANIF_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/**
 * @brief Upper-layer binding for confirmed modes.
 * @see SWS_CANIF_00691
 */
#define CANIF_CTRL_MODE_HEADER "CanSM_CanIf.h"
#define CANIF_DISPATCH_USER_CTRL_MODE_INDICATION_NAME \
    CanSM_ControllerModeIndication

/** @brief Development reports are off by default. */
#ifndef CANIF_DEV_ERROR_DETECT
#define CANIF_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(CANIF_DEV_ERROR_DETECT) */

/** @brief One controller with a single receive handle. */
#define CANIF_CONTROLLER_ID 0u
#define CANIF_HRH_COUNT     1u
#define CANIF_RX_PDU_COUNT  5u

/** @brief Local receive filter handles. */
#define CanIfConf_CanIfRxPduCfg_VehicleStatus 0u
#define CanIfConf_CanIfRxPduCfg_WheelData     1u
#define CanIfConf_CanIfRxPduCfg_BatteryData   2u
#define CanIfConf_CanIfRxPduCfg_BodyNm        3u
#define CanIfConf_CanIfRxPduCfg_LegacyNm      4u

/**
 * @brief One HTH following all HRHs.
 * @see ECUC_Can_00326
 */
#define CANIF_HTH                        CANIF_HRH_COUNT
#define CANIF_TX_PDU_COUNT               4u
#define CanIfConf_CanIfTxPduCfg_Command  0u
#define CanIfConf_CanIfTxPduCfg_FdData   1u
#define CanIfConf_CanIfTxPduCfg_BodyNm   2u
#define CanIfConf_CanIfTxPduCfg_LegacyNm 3u

#endif /* CANIF_CFG_H */

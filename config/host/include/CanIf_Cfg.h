/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.h
 * @brief Define CanIf pre-compile settings for the host ECU.
 */

#ifndef CANIF_CFG_H
#define CANIF_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enable the CAN_ID_32 transmit profile. */
#ifndef CANIF_META_DATA_SUPPORT
#define CANIF_META_DATA_SUPPORT STD_OFF
#endif /* !defined(CANIF_META_DATA_SUPPORT) */

/**
 * @brief CanIf controller callbacks.
 * @see SWS_CANIF_00691, SWS_CANIF_00724
 */
#define CANIF_CTRL_MODE_HEADER "CanSM_CanIf.h"
#define CANIF_DISPATCH_USER_CTRL_MODE_INDICATION_NAME \
    CanSM_ControllerModeIndication
#define CANIF_DISPATCH_USER_CTRL_BUS_OFF_NAME CanSM_ControllerBusOff

/**
 * @brief Support baud rate changes.
 * @see ECUC_CanIf_00838
 */
#ifndef CANIF_SET_BAUDRATE_API
#define CANIF_SET_BAUDRATE_API STD_ON
#endif /* !defined(CANIF_SET_BAUDRATE_API) */

/**
 * @brief Simulate Tx confirmations in passive mode.
 * @see ECUC_CanIf_00837
 */
#ifndef CANIF_TX_OFFLINE_ACTIVE_SUPPORT
#define CANIF_TX_OFFLINE_ACTIVE_SUPPORT STD_ON
#endif /* !defined(CANIF_TX_OFFLINE_ACTIVE_SUPPORT) */

/**
 * @brief Keep confirmation history per controller.
 * @see ECUC_CanIf_00733
 */
#ifndef CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT
#define CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT STD_ON
#endif /* !defined(CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT) */

/** @brief Development reports are off by default. */
#ifndef CANIF_DEV_ERROR_DETECT
#define CANIF_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(CANIF_DEV_ERROR_DETECT) */

/** @brief Single controller and HRHs, including the unused HRH1. */
#define CANIF_CONTROLLER_ID 0u
#define CANIF_HRH_COUNT     2u
#define CANIF_RX_PDU_COUNT  2u

/** @brief Local receive filter handles. */
#define CanIfConf_CanIfRxPduCfg_VehicleStatus 0u
#define CanIfConf_CanIfRxPduCfg_WheelData     1u

/**
 * @brief One HTH following all HRHs.
 * @see ECUC_Can_00326
 */
#define CANIF_HTH                       (CANIF_HRH_COUNT)
#define CANIF_TX_PDU_COUNT              2u
#define CanIfConf_CanIfTxPduCfg_Command 1u
#define CanIfConf_CanIfTxPduCfg_Limit   0u

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef CANIF_TRIGGER_TRANSMIT_SUPPORT
#define CANIF_TRIGGER_TRANSMIT_SUPPORT STD_OFF
#endif /* !defined(CANIF_TRIGGER_TRANSMIT_SUPPORT) */
#define CANIF_TX_PARTITION 0u

/** @brief Driver capabilities of the shared transmit hardware object. */
#ifndef CAN_TRIGGER_TRANSMIT_ENABLE
#define CAN_TRIGGER_TRANSMIT_ENABLE CANIF_TRIGGER_TRANSMIT_SUPPORT
#endif /* !defined(CAN_TRIGGER_TRANSMIT_ENABLE) */
#ifndef CAN_OBJECT_PAYLOAD_LENGTH
#define CAN_OBJECT_PAYLOAD_LENGTH 64u
#endif /* !defined(CAN_OBJECT_PAYLOAD_LENGTH) */

#endif /* CANIF_CFG_H */

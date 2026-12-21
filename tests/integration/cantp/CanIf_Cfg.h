/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanIf_Cfg.h
 * @brief Define CanIf pre-compile settings for the transport test ECU.
 */

#ifndef CANIF_CFG_H
#define CANIF_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

#define CANIF_META_DATA_SUPPORT                 STD_ON
#define CANIF_SET_BAUDRATE_API                  STD_ON
#define CANIF_TX_OFFLINE_ACTIVE_SUPPORT         STD_ON
#define CANIF_PUBLIC_TX_CONFIRM_POLLING_SUPPORT STD_ON
#define CANIF_CTRL_MODE_HEADER                  "CanSM_CanIf.h"
#define CANIF_DISPATCH_USER_CTRL_MODE_INDICATION_NAME \
    CanSM_ControllerModeIndication
#define CANIF_DISPATCH_USER_CTRL_BUS_OFF_NAME CanSM_ControllerBusOff

/* Keep the host HRHs and append the transport pairs after the IF PDUs. */
#define CANIF_CONTROLLER_ID            0u
#define CANIF_HRH_COUNT                2u
#define CANIF_HTH                      CANIF_HRH_COUNT
#define CANIF_RX_PDU_COUNT             (2u + (LSDUR_TP_RX_ROUTE_COUNT))
#define CANIF_TX_PDU_COUNT             (2u + (LSDUR_TP_TX_ROUTE_COUNT))
#define CANIF_TRIGGER_TRANSMIT_SUPPORT STD_OFF
#define CAN_TRIGGER_TRANSMIT_ENABLE    STD_OFF
#define CAN_OBJECT_PAYLOAD_LENGTH      64u
#define CANIF_TX_PARTITION             0u

#endif /* CANIF_CFG_H */

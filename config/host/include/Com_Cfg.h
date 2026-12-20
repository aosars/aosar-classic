/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Define Com pre-compile settings for the host ECU.
 */

#ifndef COM_CFG_H
#define COM_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/* Public switch values expand to STD_ON or STD_OFF. */
#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enable the CAN_ID_32 profile. */
#ifndef COM_META_DATA_SUPPORT
#define COM_META_DATA_SUPPORT STD_OFF
#endif /* !defined(COM_META_DATA_SUPPORT) */

/** @brief Transmit timeout notifications are off by default. */
#ifndef AOSAR_HOST_TX_NOTIFICATIONS
#define AOSAR_HOST_TX_NOTIFICATIONS STD_OFF
#endif /* !defined(AOSAR_HOST_TX_NOTIFICATIONS) */

#if (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON
/** @brief Application supplies the Command callback followed by Limit. */
#define COM_TX_TIMEOUT_CALLBACK_COUNT 2u
#else
#define COM_TX_TIMEOUT_CALLBACK_COUNT 0u
#endif /* (AOSAR_HOST_TX_NOTIFICATIONS) == STD_ON */

/** @brief Development reports are off by default. */
#ifndef COM_DEV_ERROR_DETECT
#define COM_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(COM_DEV_ERROR_DETECT) */

/** @brief Ungrouped reception has no invalid values or deadline monitoring. */
#define COM_RX_FILTER                 STD_OFF
#define COM_RX_INVALID                STD_OFF
#define COM_RX_INV_CALLBACK_COUNT     0u
#define COM_RX_DM                     STD_OFF
#define COM_RX_ACK_CALLBACK_COUNT     0u
#define COM_RX_TIMEOUT_CALLBACK_COUNT 0u
#define COM_RX_TIMEOUT_DEM            STD_OFF

/** @brief All default I-PDUs start at initialization. */
#define COM_IPDU_GROUP_COUNT 0u

/** @brief Receive I-PDUs selected by PduR. */
#define COM_RX_IPDU_COUNT          2u
#define ComConf_ComIPdu_StatusIPdu 0u
#define ComConf_ComIPdu_WheelIPdu  1u

/** @brief Signal groups use receive handles first, then transmit handles. */
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API STD_OFF
#define COM_RX_SHADOW_COUNT               0u
#define COM_TX_SHADOW_COUNT               0u
#define COM_RX_SIGNAL_GROUP_COUNT         0u
#define COM_TX_SIGNAL_GROUP_COUNT         0u
#define COM_RX_MAX_GROUP_SIGNALS          1u

/** @brief Signal storage and application handles. */
#define COM_RX_ARRAY_STORAGE         STD_OFF
#define COM_RX_ARRAY_BYTES           0u
#define COM_RX_SIGNAL_COUNT          2u
#define ComConf_ComSignal_StatusByte 0u
#define ComConf_ComSignal_WheelByte  1u

/**
 * @brief Apply minimum delay to cyclic and repeated transmissions.
 * @see ECUC_Com_00788
 */
#ifndef COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#endif /* !defined(COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION) */

/**
 * @brief Request a retry after a synchronous lower-layer rejection.
 * @see ECUC_Com_00780
 */
#ifndef COM_RETRY_FAILED_TRANSMIT_REQUESTS
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS STD_OFF
#endif /* !defined(COM_RETRY_FAILED_TRANSMIT_REQUESTS) */

/** @brief Transmit I-PDUs indexed by local confirmation handle. */
#define COM_TX_IPDU_COUNT       2u
#define ComConf_ComIPdu_Command 0u
#define ComConf_ComIPdu_Limit   1u

/** @brief Application transmit handles follow the receive range. */
#define COM_TX_SIGNAL_COUNT            4u
#define ComConf_ComSignal_CommandState ((COM_RX_SIGNAL_COUNT) + 0u)
#define ComConf_ComSignal_CommandValue ((COM_RX_SIGNAL_COUNT) + 1u)
#define ComConf_ComSignal_CommandByte  ((COM_RX_SIGNAL_COUNT) + 2u)
#define ComConf_ComSignal_LimitValue   ((COM_RX_SIGNAL_COUNT) + 3u)

/** @brief Synchronous Tx pulls in the single host partition. */
#ifndef COM_TRIGGER_TRANSMIT_SUPPORT
#define COM_TRIGGER_TRANSMIT_SUPPORT STD_OFF
#endif /* !defined(COM_TRIGGER_TRANSMIT_SUPPORT) */
#define COM_TX_PARTITION 0u

#endif /* COM_CFG_H */

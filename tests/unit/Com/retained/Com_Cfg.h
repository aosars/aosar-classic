/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Buffered IF peer with delayed and time-sensitive receptions.
 */

#ifndef COM_CFG_H
#define COM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define COM_IPDU_GROUP_COUNT     4u
#define COM_IPDU_GROUP_REF_COUNT 6u
#define COM_DMA_THRESHOLD        4u
/* One buffered TP session consumes the remaining I-PDU in each direction. */
#ifdef TEST_MIXED
#define COM_RX_RETAINED_COUNT     3u
#define COM_RX_TP_COUNT           1u
#define COM_TX_TP_COUNT           1u
#define COM_RX_TP_BYTES           8u
#define COM_TX_TP_BYTES           8u
#define COM_RX_TP_MAX_LENGTH      8u
#define COM_TX_TP_MAX_LENGTH      8u
#define COM_CANCELLATION_SUPPORT  STD_OFF
#define COM_TX_ERROR_NOTIFICATION STD_OFF
#define COM_TX_METADATA_COUNT     0u
#else
#define COM_RX_RETAINED_COUNT 4u
#define COM_TX_METADATA_COUNT 1u
#endif /* defined(TEST_MIXED) */
#define COM_TX_RETAINED_COUNT 2u

#define COM_RX_IPDU_COUNT             4u
#define COM_RX_SIGNAL_COUNT           8u
#define COM_RX_ARRAY_STORAGE          STD_ON
#define COM_RX_ARRAY_BYTES            7u
#define COM_RX_SIGNAL_GROUP_COUNT     0u
#define COM_RX_SHADOW_COUNT           0u
#define COM_RX_MAX_GROUP_SIGNALS      1u
#define COM_RX_FILTER                 STD_OFF
#define COM_RX_INVALID                STD_OFF
#define COM_RX_DM                     STD_ON
#define COM_RX_TIMEOUT_DEM            STD_ON
#define COM_TIMEOUT_EVENT_COUNT       2u
#define COM_MAIN_RX_TIME_BASE_US      1000u
#define COM_RX_CALLOUT_COUNT          1u
#define COM_RX_ACK_CALLBACK_COUNT     1u
#define COM_RX_INV_CALLBACK_COUNT     0u
#define COM_RX_TIMEOUT_CALLBACK_COUNT 1u

#define COM_TX_IPDU_COUNT                      3u
#define COM_TX_SIGNAL_COUNT                    3u
#define COM_TX_SIGNAL_GROUP_COUNT              0u
#define COM_TX_SHADOW_COUNT                    0u
#define COM_TX_TIMEOUT_CALLBACK_COUNT          0u
#define COM_TX_ACK_CALLBACK_COUNT              1u
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#ifndef COM_RETRY_FAILED_TRANSMIT_REQUESTS
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS STD_OFF
#endif /* !defined(COM_RETRY_FAILED_TRANSMIT_REQUESTS) */
#define COM_TRIGGER_TRANSMIT_SUPPORT      STD_OFF
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API STD_OFF
#define COM_META_DATA_SUPPORT             STD_ON
#define COM_RX_METADATA_COUNT             0u

#endif /* COM_CFG_H */

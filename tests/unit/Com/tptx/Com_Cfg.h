/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Buffered TP transmission with independent timing policies.
 */
#ifndef COM_CFG_H
#define COM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define COM_RX_IPDU_COUNT             1u
#define COM_RX_SIGNAL_COUNT           1u
#define COM_RX_ARRAY_BYTES            0u
#define COM_RX_SIGNAL_GROUP_COUNT     0u
#define COM_RX_SHADOW_COUNT           0u
#define COM_RX_MAX_GROUP_SIGNALS      1u
#define COM_RX_METADATA_COUNT         0u
#define COM_RX_FILTER                 STD_OFF
#define COM_RX_INVALID                STD_OFF
#define COM_RX_DM                     STD_OFF
#define COM_RX_TIMEOUT_DEM            STD_OFF
#define COM_TX_TIMEOUT_DEM            STD_ON
#define COM_RX_TIMEOUT_CALLBACK_COUNT 0u
#define COM_RX_ACK_CALLBACK_COUNT     0u
#define COM_RX_INV_CALLBACK_COUNT     0u

#define COM_IPDU_GROUP_COUNT                   2u
#define COM_IPDU_GROUP_REF_COUNT               6u
#define COM_TX_IPDU_COUNT                      5u
#define COM_TX_TP_COUNT                        5u
#define COM_TX_TP_BYTES                        (520u + 8u + 8u + 72u + 8u)
#define COM_TX_TP_MAX_LENGTH                   520u
#define COM_TX_SIGNAL_COUNT                    6u
#define COM_TX_SIGNAL_GROUP_COUNT              0u
#define COM_TX_SHADOW_COUNT                    0u
#define COM_TX_ACK_CALLBACK_COUNT              1u
#define COM_TX_CALLOUT_COUNT                   1u
#define COM_TX_METADATA_COUNT                  1u
#define COM_META_DATA_SUPPORT                  STD_ON
#define COM_TRIGGER_TRANSMIT_SUPPORT           STD_OFF
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API      STD_OFF
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#ifndef COM_TX_TIMEOUT_CALLBACK_COUNT
#ifdef AOSAR_TEST_FULL_TIMEOUT_TABLE
#define COM_TX_TIMEOUT_CALLBACK_COUNT 65536u
#else
#define COM_TX_TIMEOUT_CALLBACK_COUNT 1u
#endif /* defined(AOSAR_TEST_FULL_TIMEOUT_TABLE) */
#endif /* !defined(COM_TX_TIMEOUT_CALLBACK_COUNT) */
#ifndef COM_RETRY_FAILED_TRANSMIT_REQUESTS
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS STD_ON
#endif /* !defined(COM_RETRY_FAILED_TRANSMIT_REQUESTS) */

#endif /* COM_CFG_H */

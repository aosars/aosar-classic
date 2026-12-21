/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Expose two IF and two TP handles to the Com test peer.
 */
#ifndef COM_CFG_H
#define COM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define COM_RX_IPDU_COUNT                      4u
#define COM_TX_IPDU_COUNT                      4u
#define COM_RX_SIGNAL_COUNT                    4u
#define COM_TX_SIGNAL_COUNT                    4u
#define COM_RX_TP_COUNT                        2u
#define COM_TX_TP_COUNT                        2u
#define COM_RX_TP_BYTES                        68u
#define COM_TX_TP_BYTES                        68u
#define COM_RX_TP_MAX_LENGTH                   61u
#define COM_TX_TP_MAX_LENGTH                   61u
#define COM_RX_METADATA_COUNT                  1u
#define COM_TX_METADATA_COUNT                  1u
#define COM_META_DATA_SUPPORT                  STD_ON
#define COM_RX_FILTER                          STD_OFF
#define COM_RX_INVALID                         STD_OFF
#define COM_RX_DM                              STD_OFF
#define COM_RX_TIMEOUT_DEM                     STD_OFF
#define COM_RX_ACK_CALLBACK_COUNT              0u
#define COM_RX_INV_CALLBACK_COUNT              0u
#define COM_RX_TIMEOUT_CALLBACK_COUNT          0u
#define COM_TX_TIMEOUT_CALLBACK_COUNT          0u
#define COM_RX_SIGNAL_GROUP_COUNT              0u
#define COM_TX_SIGNAL_GROUP_COUNT              0u
#define COM_RX_SHADOW_COUNT                    0u
#define COM_TX_SHADOW_COUNT                    0u
#define COM_IPDU_GROUP_COUNT                   0u
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API      STD_OFF
#define COM_TRIGGER_TRANSMIT_SUPPORT           STD_OFF
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS     STD_OFF

#endif /* COM_CFG_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Com_Cfg.h
 * @brief Size the loopback ECU for five simultaneous TP images per direction.
 */
#ifndef TEST_CANTP_STACK_COM_CFG_H
#define TEST_CANTP_STACK_COM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define COM_RX_IPDU_COUNT                      7u
#define COM_TX_IPDU_COUNT                      7u
#define COM_RX_SIGNAL_COUNT                    9u
#define COM_TX_SIGNAL_COUNT                    9u
#define COM_RX_TP_COUNT                        5u
#define COM_TX_TP_COUNT                        5u
#define COM_RX_TP_BYTES                        (128u + 520u + 12u + 63u + 520u)
#define COM_TX_TP_BYTES                        (128u + 520u + 12u + 63u + 520u)
#define COM_RX_TP_MAX_LENGTH                   520u
#define COM_TX_TP_MAX_LENGTH                   520u
#define COM_RX_METADATA_COUNT                  2u
#define COM_TX_METADATA_COUNT                  2u
#define COM_META_DATA_SUPPORT                  STD_ON
#define COM_RX_FILTER                          STD_OFF
#define COM_RX_INVALID                         STD_OFF
#define COM_RX_DM                              STD_ON
#define COM_RX_ACK_CALLBACK_COUNT              0u
#define COM_RX_INV_CALLBACK_COUNT              0u
#define COM_RX_TIMEOUT_CALLBACK_COUNT          1u
#define COM_TX_TIMEOUT_CALLBACK_COUNT          1u
#define COM_RX_SIGNAL_GROUP_COUNT              0u
#define COM_TX_SIGNAL_GROUP_COUNT              0u
#define COM_RX_SHADOW_COUNT                    0u
#define COM_TX_SHADOW_COUNT                    0u
#define COM_IPDU_GROUP_COUNT                   2u
#define COM_ENABLE_SIGNAL_GROUP_ARRAY_API      STD_OFF
#define COM_TRIGGER_TRANSMIT_SUPPORT           STD_OFF
#define COM_ENABLE_MDT_FOR_CYCLIC_TRANSMISSION STD_ON
#define COM_RETRY_FAILED_TRANSMIT_REQUESTS     STD_ON

/* The deferred tail needs separate pending and published storage. */
#define COM_RX_ARRAY_BYTES             (128u + 520u + 12u + 56u + (2u * 512u))
#define COM_RX_MAX_GROUP_SIGNALS       1u
#define COM_IPDU_GROUP_REF_COUNT       10u
#define COM_RX_METADATA_DEFERRED_COUNT 1u
#define COM_RX_CALLOUT_COUNT           1u
#define COM_TX_CALLOUT_COUNT           1u

/* Only the loopback executable supplies the Dem test double. */
#ifndef COM_RX_TIMEOUT_DEM
#define COM_RX_TIMEOUT_DEM STD_OFF
#endif /* !defined(COM_RX_TIMEOUT_DEM) */
#if (COM_RX_TIMEOUT_DEM) == STD_ON
#define COM_TIMEOUT_EVENT_COUNT 2u
#endif /* (COM_RX_TIMEOUT_DEM) == STD_ON */

#endif /* TEST_CANTP_STACK_COM_CFG_H */

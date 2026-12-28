/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file PduR_Cfg.h
 * @brief Serial IF peer implementing the Com release service.
 */

#ifndef PDUR_CFG_H
#define PDUR_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#ifdef TEST_MIXED
#define PDUR_RX_ROUTE_COUNT    3u
#define PDUR_TP_RX_ROUTE_COUNT 1u
#define PDUR_TX_ROUTE_COUNT    2u
#define PDUR_TP_TX_ROUTE_COUNT 1u
#else
#define PDUR_RX_ROUTE_COUNT 4u
#define PDUR_TX_ROUTE_COUNT 3u
#endif /* defined(TEST_MIXED) */
#define PDUR_COM_RELEASE_RX_BUFFER    STD_ON
#define PDUR_TRIGGER_TRANSMIT_SUPPORT STD_OFF

#endif /* PDUR_CFG_H */

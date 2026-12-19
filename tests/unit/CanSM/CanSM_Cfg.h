/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.h
 * @brief Exercise two networks with distinct recovery policies.
 */

#ifndef CANSM_CFG_H
#define CANSM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

/**
 * @brief Support baud rate changes.
 * @see ECUC_CanSM_00343
 */
#ifndef CANSM_SET_BAUDRATE_API
#define CANSM_SET_BAUDRATE_API STD_ON
#endif /* !defined(CANSM_SET_BAUDRATE_API) */

/**
 * @brief ECU passive mode requires CanIf support.
 * @see ECUC_CanSM_00349
 */
#ifndef CANSM_TX_OFFLINE_ACTIVE_SUPPORT
#define CANSM_TX_OFFLINE_ACTIVE_SUPPORT STD_ON
#endif /* !defined(CANSM_TX_OFFLINE_ACTIVE_SUPPORT) */

/* Leave the shifts ungrouped to check that CanSM uses the full 10 ms
 * period and adds the initial attempt after evaluating the retry limit. */
#define CANSM_NETWORK_HANDLE                  9u
#define CANSM_NETWORK_COUNT                   2u
#define CANSM_CONTROLLER_COUNT                3u
#define CANSM_TRCV_SUPPORT                    STD_ON
#define CANSM_TRCV_HEADER                     "Aosar_HostCanPn.h"
#define CANSM_DEM_SUPPORT                     STD_ON
#define CANSM_GET_BUS_OFF_DELAY_HEADER        "delay.h"
#define CANSM_GET_BUS_OFF_DELAY_FUNCTION      test_delay
#define CANSM_MAIN_FUNCTION_PERIOD_MS         20u >> 1u
#define CANSM_MODE_REQUEST_REPETITION_TIME_MS 15u
#define CANSM_MODE_REQUEST_REPETITION_MAX     4u >> 1u

#endif /* CANSM_CFG_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.h
 * @brief Bind the same pair to separate networks or a single group.
 */

#ifndef TEST_NETWORK_CANSM_CFG_H
#define TEST_NETWORK_CANSM_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

#define CANSM_MAIN_FUNCTION_PERIOD_MS         10u
#define CANSM_MODE_REQUEST_REPETITION_TIME_MS 20u
#define CANSM_MODE_REQUEST_REPETITION_MAX     2u
#define CANSM_SET_BAUDRATE_API                STD_ON
#define CANSM_TX_OFFLINE_ACTIVE_SUPPORT       STD_ON
#define CANSM_TRCV_SUPPORT                    STD_OFF
#define CANSM_DEM_SUPPORT                     STD_OFF
#define CANSM_CONTROLLER_COUNT                2u
#ifdef TEST_GROUPED
#define CANSM_NETWORK_COUNT  1u
#define CANSM_SINGLE_NETWORK STD_ON
#else
#define CANSM_NETWORK_COUNT 2u
#endif /* defined(TEST_GROUPED) */
#define CANSM_TX_DRAIN_HEADER     "Aosar_HostCan.h"
#define CANSM_CONTROLLER_TX_DRAIN Aosar_HostCanDrainController

#endif /* TEST_NETWORK_CANSM_CFG_H */

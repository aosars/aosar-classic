/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.h
 * @brief Bind the physical CAN network and controller request timing.
 */

#ifndef CANSM_CFG_H
#define CANSM_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "Std_Types.h"     /* IWYU pragma: export */

/** @brief Report CanSM development errors only when requested. */
#ifndef CANSM_DEV_ERROR_DETECT
#define CANSM_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(CANSM_DEV_ERROR_DETECT) */

/** @brief One physical channel, independent of logical NM handles. */
#define CANSM_NETWORK_HANDLE 0u

/** @brief Host schedule and repetition interval in milliseconds. */
#define CANSM_MAIN_FUNCTION_PERIOD_MS         10u
#define CANSM_MODE_REQUEST_REPETITION_TIME_MS 20u
#define CANSM_MODE_REQUEST_REPETITION_MAX     2u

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

/** @brief Optional host transceiver supplied by the integration. */
#ifndef CANSM_TRCV_SUPPORT
#define CANSM_TRCV_SUPPORT STD_OFF
#endif /* !defined(CANSM_TRCV_SUPPORT) */
#if (CANSM_TRCV_SUPPORT) == STD_ON
#define CANSM_TRCV_HEADER "Aosar_HostCanPn.h"
#define CANSM_TRCV_ID     1u
#endif /* (CANSM_TRCV_SUPPORT) == STD_ON */

/** @brief No Dem event is bound on the single physical host network. */
#define CANSM_DEM_SUPPORT      STD_OFF
#define CANSM_NETWORK_COUNT    1u
#define CANSM_CONTROLLER_COUNT 1u

/** @brief Omit pairwise checks for the single host network and controller. */
#define CANSM_SINGLE_NETWORK    STD_ON
#define CANSM_SINGLE_CONTROLLER STD_ON

/** @brief Keep the last NM confirmation routable when switching to Silent. */
#define CANSM_TX_DRAIN_HEADER     "Aosar_HostCan.h"
#define CANSM_CONTROLLER_TX_DRAIN Aosar_HostCanDrainController

#endif /* CANSM_CFG_H */

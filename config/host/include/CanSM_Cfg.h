/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.h
 * @brief Bind the physical CAN network and controller request timing.
 */

#ifndef CANSM_CFG_H
#define CANSM_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "CanIf_Cfg.h"     /* IWYU pragma: export */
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
 * @brief Controller references in local storage order.
 * @see ECUC_CanSM_00141
 */
#define CANSM_CONTROLLER_COUNT 1u
#define CANSM_CONTROLLER_IDS   { CANIF_CONTROLLER_ID }

#endif /* CANSM_CFG_H */

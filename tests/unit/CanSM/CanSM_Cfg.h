/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_Cfg.h
 * @brief Exercise partial indications on one network with two controllers.
 */

#ifndef CANSM_CFG_H
#define CANSM_CFG_H

#define CANSM_NETWORK_HANDLE                  9u
#define CANSM_CONTROLLER_COUNT                2u
#define CANSM_CONTROLLER_IDS                  { 1u, 4u }
#define CANSM_MAIN_FUNCTION_PERIOD_MS         10u
#define CANSM_MODE_REQUEST_REPETITION_TIME_MS 15u
#define CANSM_MODE_REQUEST_REPETITION_MAX     2u

#endif /* CANSM_CFG_H */

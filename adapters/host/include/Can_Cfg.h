/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: MPL-2.0 OR LicenseRef-AOSAR-Commercial */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, use this file under a separate written commercial
 * agreement as described in LICENSES/LicenseRef-AOSAR-Commercial.txt.
 */

/**
 * @file Can_Cfg.h
 * @brief Define the shared pre-compile baud profiles of the host driver.
 */

#ifndef CAN_CFG_H
#define CAN_CFG_H

#include "Std_Types.h" /* IWYU pragma: export */

/**
 * @brief Optional driver baud selection.
 * @see ECUC_Can_00482
 */
#ifndef CAN_SET_BAUDRATE_API
#define CAN_SET_BAUDRATE_API STD_ON
#endif /* !defined(CAN_SET_BAUDRATE_API) */

/** @brief Development detection for Can_Write. */
#ifndef CAN_DEV_ERROR_DETECT
#define CAN_DEV_ERROR_DETECT STD_OFF
#endif /* !defined(CAN_DEV_ERROR_DETECT) */

/** @name Nominal and CAN FD data phase rates
 * @see ECUC_Can_00471
 * @{ */
#define CAN_BAUDRATE_CONFIG_COUNT                   3u
#define CanConf_CanControllerBaudrateConfig_500k_2M 0u
#define CanConf_CanControllerBaudrateConfig_500k_4M 1u
#define CanConf_CanControllerBaudrateConfig_250k_2M 2u
/** @} */

#endif /* CAN_CFG_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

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

/** @name Nominal and CAN FD data phase rates
 * @see ECUC_Can_00471
 * @{ */
#define CAN_BAUDRATE_CONFIG_COUNT                   3u
#define CanConf_CanControllerBaudrateConfig_500k_2M 0u
#define CanConf_CanControllerBaudrateConfig_500k_4M 1u
#define CanConf_CanControllerBaudrateConfig_250k_2M 2u
/** @} */

#endif /* CAN_CFG_H */

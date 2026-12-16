/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM.h
 * @brief Declare CAN State Manager initialization and development errors.
 */

#ifndef CANSM_H
#define CANSM_H

#include "Aosar_Version.h" /* IWYU pragma: export */

/** @brief CAN State Manager identifier in the BSW module list. */
#define CANSM_MODULE_ID 140u

/** @name Development errors
 * @see SWS_CanSM_00654
 * @{ */
#define CANSM_E_UNINIT           0x01u
#define CANSM_E_PARAM_POINTER    0x02u
#define CANSM_E_PARAM_CONTROLLER 0x04u
/** @} */

/**
 * @brief Opaque post-build configuration.
 * @see SWS_CanSM_00597
 */
typedef struct CanSM_ConfigType CanSM_ConfigType;

/**
 * @brief Initialize the controller observations for all configured networks.
 * @param[in] ConfigPtr Pass NULL_PTR for the pre-compile configuration.
 * @pre Call once at ECU startup before enabling controller notifications.
 * @note Non-reentrant. Repeated initialization preserves controller modes.
 *       A non-null configuration is rejected without changing state.
 * @warning With development detection enabled a bad pointer stops execution.
 * @see SWS_CanSM_00023
 */
void CanSM_Init(const CanSM_ConfigType *ConfigPtr);

#endif /* CANSM_H */

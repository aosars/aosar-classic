/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanSM_CanIf.h
 * @brief Declare the controller indications delivered by CanIf.
 */

#ifndef CANSM_CANIF_H
#define CANSM_CANIF_H

#include "Aosar_Version.h" /* IWYU pragma: export */
#include "Can_GeneralTypes.h"
#include "Platform_Types.h"

/**
 * @brief Record a confirmed controller mode without changing network mode.
 * @param[in] ControllerId CanIf controller handle, not a network handle.
 * @param[in] ControllerMode Mode confirmed by the CAN driver.
 * @pre CanSM is initialized. Serialize indications for the same controller.
 * @note Invalid handles and pre-init calls leave observations unchanged.
 * @warning With development detection enabled either error stops execution
 *          after reporting to Det.
 * @see SWS_CanSM_00396, SWS_CanSM_00638
 */
void CanSM_ControllerModeIndication(uint8 ControllerId,
                                    Can_ControllerStateType ControllerMode);

#endif /* CANSM_CANIF_H */

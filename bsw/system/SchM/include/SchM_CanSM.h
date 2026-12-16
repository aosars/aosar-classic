/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file SchM_CanSM.h
 * @brief Declare the serial CAN mode schedule.
 */

#ifndef SCHM_CANSM_H
#define SCHM_CANSM_H

#include "SchM_CanSM_Type.h" /* IWYU pragma: export */

#ifdef __cplusplus
extern "C" {
#endif /* defined(__cplusplus) */

/**
 * @brief Process controller indications and advance the network one tick.
 * @pre Initialize Can and CanIf before the first scheduled call.
 * @note Non-reentrant. The host serializes callbacks and requests.
 * @see SWS_CanSM_00065, SWS_CanSM_00428
 */
void CanSM_MainFunction(void);

#ifdef __cplusplus
}
#endif /* defined(__cplusplus) */

#endif /* SCHM_CANSM_H */

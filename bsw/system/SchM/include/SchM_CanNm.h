/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file SchM_CanNm.h
 * @brief Declare the serial network management schedule.
 */

#ifndef SCHM_CANNM_H
#define SCHM_CANNM_H

#include "SchM_CanNm_Type.h" /* IWYU pragma: export */

#ifdef __cplusplus
extern "C" {
#endif /* defined(__cplusplus) */

/** @brief Advance all CanNm channels by one tick. Non-reentrant. */
void CanNm_MainFunction(void);

#ifdef __cplusplus
}
#endif /* defined(__cplusplus) */

#endif /* SCHM_CANNM_H */

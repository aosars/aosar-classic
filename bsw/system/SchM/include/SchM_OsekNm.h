/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file SchM_OsekNm.h
 * @brief Declare the serial network management schedule.
 */

#ifndef SCHM_OSEKNM_H
#define SCHM_OSEKNM_H

#include "SchM_OsekNm_Type.h" /* IWYU pragma: export */

#ifdef __cplusplus
extern "C" {
#endif /* defined(__cplusplus) */

/** @brief Advance all OsekNm channels by one tick. Non-reentrant. */
void OsekNm_MainFunction(void);

#ifdef __cplusplus
}
#endif /* defined(__cplusplus) */

#endif /* SCHM_OSEKNM_H */

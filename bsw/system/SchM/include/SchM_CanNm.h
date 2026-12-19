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

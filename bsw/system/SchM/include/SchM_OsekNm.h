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

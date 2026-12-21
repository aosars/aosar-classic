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
 * @file SchM_CanTp.h
 * @brief Declare the periodic CAN transport task.
 */

#ifndef SCHM_CANTP_H
#define SCHM_CANTP_H

/**
 * @brief Service active channels once per configured main period.
 * @pre Schedule after initialization and before shutdown.
 * @note Non-reentrant. A timeout aborts its session with a runtime report.
 * @see SWS_CanTp_00213
 */
void CanTp_MainFunction(void);

#endif /* SCHM_CANTP_H */

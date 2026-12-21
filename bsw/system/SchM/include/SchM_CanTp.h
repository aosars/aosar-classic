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
 * @pre Invoke once per PeriodUs on the serial scheduling task.
 * @note Non-reentrant. Off-state calls are silent. Retry busy copies
 * once per period. Expiry fails an active transmission once. Drain late
 * confirmations before shutdown or a planned offline transition.
 * @see SWS_CanTp_00213, SWS_CanTp_00293, SWS_CanTp_00300
 */
void CanTp_MainFunction(void);

#endif /* SCHM_CANTP_H */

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
 * @file SchM_NvM.h
 * @brief NvM scheduled service.
 */

#ifndef SCHM_NVM_H
#define SCHM_NVM_H

/**
 * @brief Execute at most one pending whole-block job.
 * @note Serialize with the module services.
 * @see SWS_NvM_00464
 */
void NvM_MainFunction(void);

#endif /* SCHM_NVM_H */

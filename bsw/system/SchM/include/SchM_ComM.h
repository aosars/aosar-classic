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
 * @file SchM_ComM.h
 * @brief Schedule ComM once per physical CAN network.
 */

#ifndef SCHM_COMM_H
#define SCHM_COMM_H

#include "ComStack_Types.h"

/**
 * @brief Advance one network by a tick before running CanSM. Non-reentrant.
 * @param[in] network CanSM handle. Shared logical channels advance together.
 * @pre ComM and its peers are initialized.
 * @note Serial task only. An invalid physical handle or uninitialized
 *       ComM stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00429
 */
void Aosar_ComMMainFunction(NetworkHandleType network);

#endif /* SCHM_COMM_H */

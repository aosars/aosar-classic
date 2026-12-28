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
 * @file ComM_BswM.h
 * @brief Control the permission to start a channel.
 */

#ifndef COMM_BSWM_H
#define COMM_BSWM_H

#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Gate pending starts. Revocation does not tear down a running bus.
 * @param[in] Channel Logical ComM handle.
 * @param[in] Allowed TRUE permits startup. Defaults to FALSE.
 * @note Serial task only. An unknown channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00871, SWS_ComM_00896
 */
void ComM_CommunicationAllowed(NetworkHandleType Channel, boolean Allowed);

#endif /* COMM_BSWM_H */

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
 * @file BswM_CanSM.h
 * @brief Declare the BswM notification supplied by the host application.
 */

#ifndef BSWM_CANSM_H
#define BSWM_CANSM_H

#include "CanSM.h"
#include "ComStack_Types.h"

/**
 * @brief Publish the CAN network state to the host mode observer.
 * @param[in] Network ComM network handle.
 * @param[in] CurrentState State reported by CanSM.
 * @see SWS_BswM_00049
 */
void BswM_CanSM_CurrentState(NetworkHandleType Network,
                             CanSM_BswMCurrentStateType CurrentState);

#endif /* BSWM_CANSM_H */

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
 * @file ComM.h
 * @brief Declare the ComM indication supplied by the host application.
 */

#ifndef COMM_H
#define COMM_H

#include "ComStack_Types.h"
#include "Rte_ComM_Type.h"

/**
 * @brief Indicate a communication mode established by CanSM.
 * @param[in] Channel ComM network handle.
 * @param[in] ComMode Established mode, passed by value.
 * @see SWS_ComM_00675
 */
void ComM_CanSM_ModeIndication(NetworkHandleType Channel,
                               ComM_ModeType ComMode);

#endif /* COMM_H */

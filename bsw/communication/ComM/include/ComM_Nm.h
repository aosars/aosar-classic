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
 * @file ComM_Nm.h
 * @brief Receive Nm indications for FULL channels.
 */

#ifndef COMM_NM_H
#define COMM_NM_H

#include "ComStack_Types.h"
#include "Nm.h"

/** @brief Pass to Nm_Init to dispatch network starts and mode changes. */
extern const Nm_ConfigType Aosar_ComMNmCallbacks;

/**
 * @brief Latch passive startup until permission and bus availability.
 * @param[in] Channel Logical handle of a FULL channel.
 * @note Serial Nm callback. An invalid channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00383
 */
void ComM_Nm_NetworkStartIndication(NetworkHandleType Channel);

/**
 * @brief Resume Full after an interrupted sleep transition.
 * @param[in] Channel Logical handle of a FULL channel.
 * @note Serial Nm callback. An invalid channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00390
 */
void ComM_Nm_NetworkMode(NetworkHandleType Channel);

/**
 * @brief Request Silent on the next scheduled step.
 * @param[in] Channel Logical handle of a FULL channel.
 * @note Serial Nm callback. An invalid channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00391
 */
void ComM_Nm_PrepareBusSleepMode(NetworkHandleType Channel);

/**
 * @brief Return the channel to No Communication.
 * @param[in] Channel Logical handle of a FULL channel.
 * @note Serial Nm callback. An invalid channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00392
 */
void ComM_Nm_BusSleepMode(NetworkHandleType Channel);

/**
 * @brief Latch a restart from the network coordinator.
 * @param[in] Channel Logical handle of a FULL channel.
 * @note Serial Nm callback. An invalid channel or uninitialized ComM
 *       stops execution with DET on and is ignored with DET off.
 * @see SWS_ComM_00792
 */
void ComM_Nm_RestartIndication(NetworkHandleType Channel);

#endif /* COMM_NM_H */

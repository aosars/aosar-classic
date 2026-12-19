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
 * @file Com_Filter.h
 * @brief Share filter state between evaluation and the owning signal paths.
 */

#ifndef COM_FILTER_H
#define COM_FILTER_H

#include "Com.h" /* IWYU pragma: export */
#include "Com_Config.h"
#include "Com_FilterConfig.h"
#include "Std_Types.h"

/** @brief Only change detection and periodic sampling need persistent state. */
typedef struct
{
    Com_SignalValueType OldValue; /**< Last accepted bits. */
    uint32 Occurrence;            /**< Sample index in the period. */
    boolean TimedOut;             /**< Accept the first sample after timeout. */
} Com_FilterStateType;

/**
 * @brief Evaluate one validated signal sample.
 * @param[in] signal Non-null, validated signal layout.
 * @param[in] filter Non-null filter validated for this signal and direction.
 * @param[in,out] state Non-null per-signal history. Sampling advances even
 *                      when the current sample fails the filter.
 * @param[in] value Scalar bits, ignored for array signals.
 * @param[in] transmit TRUE for Tx mode selection, FALSE for Rx filtering.
 * @retval TRUE The filter condition holds.
 * @retval FALSE The filter condition does not hold.
 * @pre Hold RxSignal or TxIPdu for the direction, except during serial init.
 */
boolean Com_EvaluateFilter(const Com_SignalConfigType *signal,
                           const Com_FilterType *filter,
                           Com_FilterStateType *state,
                           Com_SignalValueType value, boolean transmit);

#endif /* COM_FILTER_H */

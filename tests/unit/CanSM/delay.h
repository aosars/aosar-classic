/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file delay.h
 * @brief Select a delay in cycles or the configured fallback.
 */

#ifndef DELAY_H
#define DELAY_H

#include "ComStack_Types.h"
#include "Std_Types.h"

/**
 * @brief Select a recovery delay for the current test.
 * @param[in] network Test network handle.
 * @param[out] delayCyclesPtr Non-null output in main function cycles.
 *                            A value of 255 selects the configured delay.
 */
void test_delay(NetworkHandleType network, uint8 *delayCyclesPtr);

#endif /* DELAY_H */

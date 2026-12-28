/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_dem.h
 * @brief Native Com checks against the optional ECU event table.
 */
#ifndef AOSAR_CHECK_DEM_H
#define AOSAR_CHECK_DEM_H

#include "Std_Types.h"

/**
 * @brief Check event keys and the eligibility of Com timeout references.
 * @pre Any explicit Com event list has passed Com_ValidateTimeoutEvents.
 * @retval TRUE Keys are ordered and all selected events accept Com reports.
 * @retval FALSE A key or binding is invalid. The checker prints its ID.
 */
boolean Aosar_CheckComDem(void);

#endif /* AOSAR_CHECK_DEM_H */

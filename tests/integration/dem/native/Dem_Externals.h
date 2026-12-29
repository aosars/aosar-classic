/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Dem_Externals.h
 * @brief Normal synchronous readers in freeze element order.
 */

#ifndef DEM_EXTERNALS_H
#define DEM_EXTERNALS_H

#include "Std_Types.h"

Std_ReturnType App_DemReadNetwork(uint8 *Buffer);
Std_ReturnType App_DemReadVoltage(uint8 *Buffer);
Std_ReturnType App_DemReadQuality(uint8 *Buffer);
Std_ReturnType App_DemReadState(uint8 *Buffer);
Std_ReturnType App_DemReadService(uint8 *Buffer);

#define AOSAR_DEM_FREEZE_READERS \
    { App_DemReadNetwork, App_DemReadVoltage, App_DemReadQuality, \
      App_DemReadState, App_DemReadService }

#endif /* DEM_EXTERNALS_H */

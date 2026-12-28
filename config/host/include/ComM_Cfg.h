/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComM_Cfg.h
 * @brief Bind two direct LIGHT users to the host CAN network.
 */

#ifndef COMM_CFG_H
#define COMM_CFG_H

#include "ComStack_Types.h"
#include "Std_Types.h"

#define ComMConf_ComMChannel_Powertrain 0u
#define ComMConf_ComMUser_Diagnostics   0u
#define ComMConf_ComMUser_Telemetry     42u

#define AOSAR_COMM_USER_COUNT       2u
#define AOSAR_COMM_MAIN_PERIOD_US   10000u
#define AOSAR_COMM_MIN_FULL_US      25000u
#define AOSAR_COMM_LIGHT_TIMEOUT_US 15000u

typedef struct
{
    NetworkHandleType Channel; /**< CanSM network handle. */
    uint32 MinFullTicks;      /**< Minimum request time, rounded up in ticks. */
    uint32 LightTimeoutTicks; /**< Additional sleep delay, rounded up. */
    uint16 Users[AOSAR_COMM_USER_COUNT]; /**< Ascending IDs, 0 to 65534. */
} Aosar_ComMChannelType;

extern const Aosar_ComMChannelType Aosar_ComMChannel;

#endif /* COMM_CFG_H */

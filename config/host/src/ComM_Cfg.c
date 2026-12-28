/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file ComM_Cfg.c
 * @brief Round the minimum Full duration and LIGHT timeout independently.
 */

#include "ComM_Cfg.h"

const Aosar_ComMChannelType Aosar_ComMChannel = {
    .Channel = ComMConf_ComMChannel_Powertrain,
    .MinFullTicks = 3u,
    .LightTimeoutTicks = 2u,
    .Users = { ComMConf_ComMUser_Diagnostics, ComMConf_ComMUser_Telemetry }
};

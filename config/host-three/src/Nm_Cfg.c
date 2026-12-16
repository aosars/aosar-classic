/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Nm_Cfg.c
 * @brief Bind the body and legacy networks to independent BusNm protocols.
 */

#include "Nm_Cfg.h"
#include "Nm_Config.h"
#include "NmStack_Types.h"

const Nm_ChannelConfigType Nm_Channels[NM_CHANNEL_COUNT] = {
    [NM_PDU_BODY] = {
        .Network = NmConf_NmChannelConfig_Body,
        .Bus = NM_BUSNM_CANNM,
        .NodeId = 0x11u,
        .Timing.Can = { .Cycle = 2u,
                        .Repeat = 4u,
                        .Timeout = 6u,
                        .WaitSleep = 3u },
    },
    [NM_PDU_LEGACY] = {
        .Network = NmConf_NmChannelConfig_Legacy,
        .Bus = NM_BUSNM_GENERICNM,
        .NodeId = 0x21u,
        .Timing.Osek = { .PeerId = 0x22u,
                         .Typical = 2u,
                         .Maximum = 5u,
                         .Error = 8u,
                         .WaitSleep = 3u,
                         .RetryLimit = 2u },
    }
};

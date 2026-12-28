/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file CanTp_Cfg.c
 * @brief Five Rx and four Tx N-SDUs with eight frame slots each way.
 */
#include "CanTp_Cfg.h"
#include "CanTp_Config.h"
#include "Std_Types.h"
#include <CanTp_Channels.h>

/* The last N-SDU in each direction fits a single frame. All others
 * have a dedicated reverse FC path after the data frames. The first
 * two callback handles deliberately differ from their N-SDU IDs.
 * Put the FD pair on channel one so both senders can wait for CTS. */
static const CanTp_FrameType inputs[] = {
    { 1u, 0x301u, 8u, FALSE },       { 2u, 0x40000302u, 64u, FALSE },
    { 3u, 0x303u, 8u, FALSE },       { 4u, 0x304u, 8u, FALSE },
    { 5u, 0x305u, 8u, FALSE },       { 6u, 0x311u, 8u, FALSE },
    { 7u, 0x40000312u, 64u, FALSE }, { 0u, 0x313u, 8u, FALSE },
};
static const CanTp_FrameType outputs[] = {
    { 3u, 0x301u, 8u, FALSE }, { 4u, 0x40000302u, 64u, FALSE },
    { 5u, 0x303u, 8u, FALSE }, { 6u, 0x304u, 8u, FALSE },
    { 7u, 0x311u, 8u, FALSE }, { 0u, 0x40000312u, 64u, FALSE },
    { 1u, 0x313u, 8u, FALSE }, { 2u, 0x314u, 8u, FALSE },
};

static const CanTp_RxNSduType receivers[] = {
    { .Link = { .Id = 0u,
                .CallbackId = 1u,
                .Length = 10u,
                .DataFrame = 0u,
                .FcSlot = 5u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 1u,
                .CallbackId = 0u,
                .Length = 69u,
                .Channel = 1u,
                .DataFrame = 1u,
                .FcSlot = 6u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 2u,
                .CallbackId = 2u,
                .Length = 8u,
                .DataFrame = 2u,
                .FcSlot = 7u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 3u,
                .CallbackId = 3u,
                .Length = 8u,
                .DataFrame = 3u,
                .FcSlot = 8u },
      .NarUs = 2000u,
      .NbrUs = 4000u,
      .NcrUs = 7000u,
      .PeerNbsUs = 10000u },
    { .Link = { .Id = 4u, .CallbackId = 4u, .Length = 1u, .DataFrame = 4u } },
};
static const CanTp_TxNSduType senders[] = {
    { .Link = { .Id = 0u,
                .CallbackId = 1u,
                .Length = 10u,
                .DataFrame = 0u,
                .FcSlot = 6u },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 1u,
                .CallbackId = 0u,
                .Length = 69u,
                .Channel = 1u,
                .DataFrame = 1u,
                .FcSlot = 7u },
      .Tc = TRUE,
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 2u,
                .CallbackId = 2u,
                .Length = 8u,
                .DataFrame = 2u,
                .FcSlot = 8u },
      .NasUs = 2000u,
      .NcsUs = 3000u,
      .NbsUs = 10000u,
      .PeerNcrUs = 7000u },
    { .Link = { .Id = 3u, .CallbackId = 3u, .Length = 1u, .DataFrame = 3u },
      .NasUs = 2000u,
      .NcsUs = 3000u },
};
const CanTp_ConfigType CanTp_Config = {
    .ChannelCount = AOSAR_CANTP_CHANNEL_COUNT,
    .PeriodUs = 1000u,
    .FlexibleDataRate = TRUE,
    .RxFrames = CANTP_TABLE(inputs),
    .TxFrames = CANTP_TABLE(outputs),
    .Rx = CANTP_TABLE(receivers),
    .Tx = CANTP_TABLE(senders),
};

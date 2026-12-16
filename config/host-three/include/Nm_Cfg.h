/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file Nm_Cfg.h
 * @brief Select the network management channels built for this ECU.
 */

#ifndef NM_CFG_H
#define NM_CFG_H

#include "Aosar_Version.h" /* IWYU pragma: export */

#include "Std_Types.h" /* IWYU pragma: export */

/** @brief Enabled BusNm implementations. Select one per channel in Nm_Cfg.c. */
#define NM_BUSNM_CANNM_ENABLED  STD_ON
#define NM_BUSNM_OSEKNM_ENABLED STD_ON

/** @brief Dense local PDU indices shared by the three routing tables. */
#define NM_PDU_BODY   0u
#define NM_PDU_LEGACY 1u

/** @brief Separate logical networks on the serial host bus. */
#define NM_CHANNEL_COUNT              2u
#define NmConf_NmChannelConfig_Body   3u
#define NmConf_NmChannelConfig_Legacy 7u

#endif /* NM_CFG_H */

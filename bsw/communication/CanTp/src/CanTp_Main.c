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
 * @file CanTp_Main.c
 * @brief Advance channel deadlines on the serial scheduling task.
 */

#include "SchM_CanTp.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Std_Types.h"

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

/* A fractional last period expires on this tick. Only the protocol
 * state machine can release ownership or report a terminal result. */
static void CanTp_Tick(CanTp_DirectionType *direction, uint32 periodUs)
{
    if (direction->Active && (direction->RemainingUs != 0u)) {
        if (direction->RemainingUs > periodUs) {
            direction->RemainingUs -= periodUs;
        } else {
            direction->RemainingUs = 0u;
        }
    }
}

void CanTp_MainFunction(void)
{
    /* The scheduler may run before Init or after Shutdown. Neither
     * case is an uninitialized-service error.
     * @see SWS_CanTp_00164, SWS_CanTp_00293, SWS_CanTp_00300 */
    if (CanTp_Runtime.State == CANTP_ON) {
        const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
        for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
            CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
            CanTp_Tick(&channel->Rx, cfg->PeriodUs);
            CanTp_Tick(&channel->Tx, cfg->PeriodUs);
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
            channel->Due = channel->Tx.Active;
#endif /* Configured Tx N-SDUs */
        }
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
        /* A callback can replace work on a later channel. Only service
         * requests that survived from the start of this period. */
        for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
            CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
            if (channel->Due) {
                CanTp_ServiceTx(channel);
            }
        }
#endif /* Configured Tx N-SDUs */
    }
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

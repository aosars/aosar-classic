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
#if defined(AOSAR_CANTP_TABLES)
#include "CanTp.h"
#include "PduR_CanTp.h"
#include "LSduR_CanTp.h"
#endif /* AOSAR_CANTP_TABLES */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

/* A fractional last period expires on this tick. Only the protocol
 * state machine can release ownership or report a terminal result. */
static uint32 CanTp_RemainingUs(uint32 remainingUs, uint32 periodUs)
{
    return (remainingUs > periodUs) ? (remainingUs - periodUs) : 0u;
}

#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
/* Report a latched N_Ar or N_Cr after any upper failure indication.
 * Hooks can start a new reception, so never read the channel here.
 * @see SWS_CanTp_00362, SWS_CanTp_00366, SWS_CanTp_00374, SWS_CanTp_00375 */
static void CanTp_ReportRxTimeout(uint8 error)
{
    CanTp_Report(CANTP_SID_MAIN, error);
    CanTp_Report(CANTP_SID_MAIN, CANTP_E_RX_COM);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
    if (error == CANTP_E_CANTPNAR_TIMEOUT_OCCURRED) {
        CanTp_ReportSecurityEvent(CANTP_SEV_TIMEOUT_A);
    } else {
        CanTp_ReportSecurityEvent(CANTP_SEV_TIMEOUT_CR);
    }
#endif /* Enabled security event references */
}
#endif /* Configured Rx N-SDUs */

void CanTp_MainFunction(void)
{
    /* The scheduler may run before Init or after Shutdown. Neither
     * case is an uninitialized-service error.
     * @see SWS_CanTp_00164, SWS_CanTp_00293, SWS_CanTp_00300 */
    if (CanTp_Runtime.State == CANTP_ON) {
        const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
        for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
            CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
            if (channel->Rx.Active) {
                channel->Rx.RemainingUs =
                    CanTp_RemainingUs(channel->Rx.RemainingUs, cfg->PeriodUs);
            }
            if (channel->Tx.Active) {
                channel->Tx.RemainingUs =
                    CanTp_RemainingUs(channel->Tx.RemainingUs, cfg->PeriodUs);
            }
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_RX_ROUTE_COUNT) > 0)
            channel->Receiver.Due = channel->Rx.Active;
#endif /* Configured Rx N-SDUs */
#if defined(AOSAR_CANTP_TABLES) && ((PDUR_TP_TX_ROUTE_COUNT) > 0)
            CanTp_TransmissionType *sender = &channel->Sender;
            sender->Due = channel->Tx.Active;
            /* Age the separation even across block boundaries and WAIT.
             * The serial host delivers results on tick boundaries. Each
             * later tick credits one full period, capped before addition
             * because a later CTS may change STmin. */
            if (sender->Consecutive) {
                const uint32 roomUs = CANTP_MAX_STMIN_US - sender->AgeUs;
                sender->AgeUs +=
                    (cfg->PeriodUs < roomUs) ? cfg->PeriodUs : roomUs;
            }
#endif /* Configured Tx N-SDUs */
        }
#if defined(AOSAR_CANTP_TABLES)
#if ((PDUR_TP_RX_ROUTE_COUNT) > 0) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
        /* A refused FF owns no receiver. Age outstanding OVFLW frames
         * before any synchronous report can submit another frame.
         * @see SWS_CanTp_00318, SWS_CanTp_00362 */
        CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
        queue->Due = queue->Count;
        for (uint32 i = 0u; i < queue->Due; ++i) {
            CanTp_OverflowType *reply = &queue->Items[i];
            reply->RemainingUs =
                CanTp_RemainingUs(reply->RemainingUs, cfg->PeriodUs);
        }
        uint32 expired = 0u;
        for (uint32 i = 0u; i < cfg->TxFrames.Count; ++i) {
            const uint32 remainingUs = CanTp_Runtime.OverflowUs[i];
            if (remainingUs != 0u) {
                CanTp_Runtime.OverflowUs[i] =
                    CanTp_RemainingUs(remainingUs, cfg->PeriodUs);
                if (CanTp_Runtime.OverflowUs[i] == 0u) {
                    ++expired;
                }
            }
        }
        for (uint32 i = 0u; i < expired; ++i) {
            CanTp_ReportRxTimeout(CANTP_E_CANTPNAR_TIMEOUT_OCCURRED);
        }
#endif /* Configured Rx N-SDUs and Tx frames */
        /* A callback can replace work on a later channel. Only service
         * requests that survived from the start of this period. */
        for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
            CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
            /* A previous channel can free the handle. An inline OVFLW
             * confirmation then allows this channel's CTS on this tick. */
            if (queue->Due != 0u) {
                CanTp_ServiceOverflow(i, FALSE);
            }
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
            CanTp_ServiceRx(channel);
            channel->Receiver.Due = FALSE;
            /* Both expiry and an earlier same-address restart have now
             * released the upper buffer. A Det hook may offer a new SF
             * or FF on this very channel.
             * @see SWS_CanTp_00362, SWS_CanTp_00366 */
            if (channel->Receiver.PendingTimeout != 0u) {
                const uint8 error = channel->Receiver.PendingTimeout;
                channel->Receiver.PendingTimeout = 0u;
                CanTp_ReportRxTimeout(error);
            }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
            if (channel->Sender.Due) {
                CanTp_ServiceTx(channel);
            }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
        }
#if ((PDUR_TP_RX_ROUTE_COUNT) > 0) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
        /* N_Cs may have released a BUSY copy reservation on this tick.
         * Only the original replies get this last N_Br opportunity.
         * @see SWS_CanTp_00318, SWS_CanTp_00248 */
        if (queue->Due != 0u) {
            for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
                CanTp_ServiceOverflow(i, TRUE);
            }
        }
#endif /* Configured Rx N-SDUs and Tx frames */
#endif /* AOSAR_CANTP_TABLES */
    }
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

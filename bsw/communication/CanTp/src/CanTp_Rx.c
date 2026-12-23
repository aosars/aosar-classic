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
 * @file CanTp_Rx.c
 * @brief Receive CAN transport data and send flow control frames.
 */

#include "CanTp.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "CanTp_Cfg.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "Det.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#include "Std_Types.h"

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* FC status nibbles. Overflow never owns an upper session. */
#define CANTP_CTS  0u
#define CANTP_WAIT 1u
#define CANTP_OVFL 2u

_Static_assert((LSDUR_TP_RX_ROUTE_COUNT) > 0, "Missing transport Rx frames");
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Only specific connections constrain the incoming prefix. Generic
 * prefixes come from SF/FF and are checked against that session on CF.
 * @see SWS_CanTp_00330, SWS_CanTp_00333 */
static boolean CanTp_MatchPrefix(const CanTp_ConnectionType *link, uint8 first)
{
    if (link->Generic || !CanTp_HasPrefix(link->Format)) {
        return TRUE;
    }
    return first == ((link->Format == CANTP_EXTENDED) ? link->NTa.Value
                                                      : link->NAe.Value);
}

static void CanTp_ArmRx(CanTp_ChannelType *channel, CanTp_RxPhaseType phase,
                        uint32 timeUs)
{
    channel->Receiver.Phase = phase;
    channel->Rx.RemainingUs = timeUs;
    channel->Receiver.Due = FALSE;
}

/* Between aging and dispatch, timeout takes precedence over synchronous
 * events. N_Br still permits a final capacity poll at zero.
 * @see SWS_CanTp_00311, SWS_CanTp_00313, SWS_CanTp_00222 */
static uint8 CanTp_RxTimeout(const CanTp_ChannelType *channel)
{
    const CanTp_RxPhaseType phase = channel->Receiver.Phase;
    if ((channel->Rx.RemainingUs != 0u) ||
        ((phase != CANTP_RX_DATA) && (phase != CANTP_RX_CONFIRM))) {
        return 0u;
    }
    return (phase == CANTP_RX_DATA) ? CANTP_E_CANTPNCR_TIMEOUT_OCCURRED
                                    : CANTP_E_CANTPNAR_TIMEOUT_OCCURRED;
}

static void CanTp_ClearRx(CanTp_ChannelType *channel)
{
    /* A replacement SF can finish before the original tick resumes. */
    const CanTp_ReceptionType idle = { .PendingTimeout =
                                           channel->Receiver.PendingTimeout };
    channel->Receiver = idle;
    channel->Rx.Active = FALSE;
    channel->Rx.RemainingUs = 0u;
}

/* Retire before synchronous callbacks. A submitted frame stays reserved
 * until its own confirmation, even after cancellation or expiry.
 * @see SWS_CanTp_00084, SWS_CanTp_00229, SWS_CanTp_00248 */
static void CanTp_EndRx(CanTp_ChannelType *channel, Std_ReturnType result,
                        uint8 service, uint8 error)
{
    const PduIdType id = channel->Receiver.Sdu->Link.CallbackId;
    CanTp_ClearRx(channel);
    /* Complete the old grant before a diagnostic hook can change the
     * next one or start another reception on the same row.
     * @see SWS_CanTp_00303, SWS_CanTp_00304 */
    PduR_CanTpRxIndication(id, result);
    if (error != 0u) {
        CanTp_Report(service, error);
        if (error == CANTP_E_CANTPNBR_TIMEOUT_OCCURRED) {
            CanTp_Report(service, CANTP_E_RX_COM);
        }
    }
}

/**
 * @brief End reception at the local consecutive WAIT limit.
 *
 * Zero aborts at N_Br expiry. A positive limit is reached on successful
 * confirmation, so there is no second timeout to diagnose.
 *
 * @param[in,out] channel Non-null active channel borrowed for this call.
 *     Callbacks may reuse it once the old reception is retired.
 * @param[in] service Service ID of the expiry or confirmation.
 * @param[in] error Runtime error identifying the cause of the abort.
 * @see SWS_CanTp_00223, SWS_CanTp_00229, SWS_CanTp_00373, ECUC_CanTp_00251
 */
static void CanTp_AbortAtWaitLimit(CanTp_ChannelType *channel, uint8 service,
                                   uint8 error)
{
    CanTp_EndRx(channel, E_NOT_OK, service, error);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
    CanTp_ReportSecurityEvent(CANTP_SEV_WFT_OVRN);
#endif /* Enabled security event references */
}

#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
/* Confirmation can arrive inside LSduR_CanTpTransmit. Only CTS opens
 * a block. Only a successful WAIT below the limit restarts N_Br.
 * @see SWS_CanTp_00311, SWS_CanTp_00312, SWS_CanTp_00341, SWS_CanTp_00355 */
void CanTp_ConfirmFlow(CanTp_ChannelType *channel, Std_ReturnType result)
{
    CanTp_ReceptionType *rx = &channel->Receiver;
    const CanTp_RxNSduType *sdu = rx->Sdu;
    if (result != E_OK) {
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_CONFIRM, CANTP_E_COM);
    } else if (rx->Flow == CANTP_WAIT) {
        /* A WAIT is issued only below the limit, including at UINT16_MAX. */
        ++rx->WaitCount;
        if (rx->WaitCount == sdu->WftMax) {
            CanTp_AbortAtWaitLimit(channel, CANTP_SID_CONFIRM, CANTP_E_COM);
        } else {
            CanTp_ArmRx(channel, CANTP_RX_BUFFER, sdu->NbrUs - sdu->NarUs);
        }
    } else {
        rx->WaitCount = 0u;
        rx->BlockLeft = rx->Bs;
        CanTp_ArmRx(channel, CANTP_RX_DATA, sdu->NcrUs);
    }
}

/* The FC goes back to the data source. Preserve the configured CAN
 * format and priority. Mixed retains the extension from the FF.
 * Handle rejection here. Return TRUE only if the accepted frame
 * released its handle inline so the caller may continue dispatch.
 * @see SWS_CanTp_00332, SWS_CanTp_00067, SWS_CanTp_00347, SWS_CanTp_00342 */
static boolean CanTp_SubmitFlow(const CanTp_FlowType *flow, uint8 service)
{
    const CanTp_RxNSduType *sdu = flow->Sdu;
    const CanTp_ConnectionType *link = &sdu->Link;
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[link->Channel];
    CanTp_ReceptionType *rx = &channel->Receiver;
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    const uint32 index = link->FcSlot - 1u;
    const CanTp_FrameType *frame = &cfg->TxFrames.Items[index];
    const uint32 offset = CanTp_HasPrefix(link->Format) ? 1u : 0u;
    uint8 bytes[8];
    if (offset != 0u) {
        bytes[0] = (link->Format == CANTP_EXTENDED) ? (uint8)link->NSa.Value
                                                    : flow->Prefix;
    }
    bytes[offset] = (uint8)(0x30u | flow->Status);
    bytes[offset + 1u] = flow->Bs;
    bytes[offset + 2u] = flow->STmin;
    const uint32 size = link->Padding ? 8u : (offset + 3u);
    for (uint32 i = offset + 3u; i < size; ++i) {
        bytes[i] = cfg->PaddingByte;
    }
    uint8 item[4];
    PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    if (frame->CanId32) {
        const Can_IdType id =
            (frame->CanId & 0xFFFF0000u) | CanTp_ReversePair(flow->Address);
        CanTp_WriteItem(item, 4u, id);
        pdu.MetaDataPtr = item;
    }
    const boolean overflow = flow->Status == CANTP_OVFL;
    if (overflow) {
        CanTp_Runtime.Frames[index] = CANTP_FRAME_OVFL;
        CanTp_Runtime.OverflowUs[index] = sdu->NarUs;
    } else {
        rx->Flow = flow->Status;
        CanTp_Runtime.Frames[index] = CANTP_FRAME_BUSY;
        CanTp_ArmRx(channel, CANTP_RX_CONFIRM, sdu->NarUs);
    }
    if (LSduR_CanTpTransmit(frame->LSduRId, &pdu) == E_OK) {
        return CanTp_Runtime.Frames[index] == CANTP_FRAME_FREE;
    }
    CanTp_Runtime.Frames[index] = CANTP_FRAME_FREE;
    if (overflow) {
        CanTp_Runtime.OverflowUs[index] = 0u;
        CanTp_Report(service, CANTP_E_COM);
    } else if ((rx->Sdu == sdu) && (rx->Phase == CANTP_RX_CONFIRM)) {
        CanTp_EndRx(channel, E_NOT_OK, service, CANTP_E_COM);
    } else {
        /* The receiver was already retired by a synchronous callback. */
    }
    return FALSE;
}

/* Remove a live row before any callout. Entries appended during a
 * tick are outside the aged prefix even after compaction. */
static CanTp_FlowType CanTp_TakeOverflow(uint32 index)
{
    CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
    const CanTp_FlowType reply = queue->Items[index].Flow;
    --queue->Count;
    if (index < queue->Due) {
        --queue->Due;
    }
    for (uint32 i = index; i < queue->Count; ++i) {
        queue->Items[i] = queue->Items[i + 1u];
    }
    return reply;
}

/**
 * @brief Append after the aged prefix within the channel's quota.
 * @param[in] flow Non-null refusal borrowed for this call. Copy its grant
 * and address. The ECU owns the referenced row until shutdown.
 * @param[in] remainingUs Original N_Br budget in microseconds.
 * @retval TRUE The queue owns the reply.
 * @retval FALSE This channel has exhausted its configured burst allowance.
 * @see SWS_CanTp_00122, SWS_CanTp_00318
 */
static boolean CanTp_QueueOverflow(const CanTp_FlowType *flow,
                                   uint32 remainingUs)
{
    CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
    uint32 used = 0u;
    for (uint32 i = 0u; i < queue->Count; ++i) {
        if (queue->Items[i].Flow.Sdu->Link.Channel == flow->Sdu->Link.Channel) {
            ++used;
        }
    }
    /* Each validated channel can own at most its share of the array. */
    if (used >= (AOSAR_CANTP_OVFLW_QUEUE_DEPTH)) {
        return FALSE;
    }
    queue->Items[queue->Count].Flow = *flow;
    queue->Items[queue->Count].RemainingUs = remainingUs;
    ++queue->Count;
    return TRUE;
}

/* On quota exhaustion, detect a new refusal from a synchronous hook.
 * Other handles can change independently during the same callout. */
static uint32 CanTp_OverflowCount(uint32 frame)
{
    const CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
    uint32 count = 0u;
    for (uint32 i = 0u; i < queue->Count; ++i) {
        if (queue->Items[i].Flow.Sdu->Link.FcSlot == (frame + 1u)) {
            ++count;
        }
    }
    return count;
}

/* A confirmation between ticks may have freed this handle. Queue the
 * new reply before submitting the oldest one, so a synchronous hook
 * observes the new obligation and cannot take its place.
 * @see SWS_CanTp_00318, SWS_CanTp_00248, SWS_CanTp_00332 */
static void CanTp_RequestOverflow(const CanTp_FlowType *flow,
                                  uint32 remainingUs, uint8 service)
{
    const uint32 frame = flow->Sdu->Link.FcSlot - 1u;
    while (CanTp_Runtime.Frames[frame] == CANTP_FRAME_FREE) {
        const uint32 first = CanTp_FirstOverflow(frame);
        if (first == CanTp_Runtime.Overflow.Count) {
            (void)CanTp_SubmitFlow(flow, service);
            return;
        }
        const CanTp_FlowType previous = CanTp_TakeOverflow(first);
        if (CanTp_QueueOverflow(flow, remainingUs)) {
            (void)CanTp_SubmitFlow(&previous, service);
            return;
        }
        /* Removing another channel's reply did not restore our quota.
         * Continue only after inline release with no new reply ahead
         * of us. Each pass consumes one of the original entries. */
        const uint32 pending = CanTp_OverflowCount(frame);
        const boolean released = CanTp_SubmitFlow(&previous, service);
        if (!released || (CanTp_OverflowCount(frame) != pending)) {
            CanTp_Report(service, CANTP_E_COM);
            return;
        }
    }
    if (!CanTp_QueueOverflow(flow, remainingUs)) {
        CanTp_Report(service, CANTP_E_COM);
    }
}

void CanTp_DrainOverflow(uint32 frame)
{
    /* Re-read ownership and the aged prefix after each callout. */
    while (CanTp_Runtime.Frames[frame] == CANTP_FRAME_FREE) {
        const uint32 first = CanTp_FirstOverflow(frame);
        if (first >= CanTp_Runtime.Overflow.Due) {
            break;
        }
        const CanTp_FlowType reply = CanTp_TakeOverflow(first);
        (void)CanTp_SubmitFlow(&reply, CANTP_SID_MAIN);
    }
}

void CanTp_ServiceOverflow(uint32 channelIndex, boolean finalPass)
{
    const CanTp_OverflowQueueType *queue = &CanTp_Runtime.Overflow;
    uint32 i = 0u;
    while (i < queue->Due) {
        const CanTp_OverflowType *pending = &queue->Items[i];
        const CanTp_ConnectionType *link = &pending->Flow.Sdu->Link;
        const uint32 frame = link->FcSlot - 1u;
        /* Different handles compete for the mailbox in channel order.
         * On one handle serve the oldest reply across all channels.
         * Restart after removal because a hook can change the queue. */
        if (link->Channel != channelIndex) {
            ++i;
        } else if (CanTp_Runtime.Frames[frame] == CANTP_FRAME_FREE) {
            CanTp_DrainOverflow(frame);
            i = 0u;
        } else if (finalPass && (pending->RemainingUs == 0u)) {
            (void)CanTp_TakeOverflow(i);
            CanTp_Report(CANTP_SID_MAIN, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
            CanTp_Report(CANTP_SID_MAIN, CANTP_E_RX_COM);
            i = 0u;
        } else {
            ++i;
        }
    }
}
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */

static void CanTp_Flow(CanTp_ChannelType *channel, uint8 status, uint8 service)
{
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
    const CanTp_ReceptionType *rx = &channel->Receiver;
    const CanTp_FlowType flow = { .Sdu = rx->Sdu,
                                  .Address = rx->Address,
                                  .Prefix = rx->Prefix,
                                  .Bs = rx->Bs,
                                  .STmin = rx->STmin,
                                  .Status = status };
    const uint32 index = flow.Sdu->Link.FcSlot - 1u;
    const uint32 remainingUs = channel->Rx.RemainingUs;
    if (status == CANTP_OVFL) {
        /* A refused FF owns no upper buffer, even while its FC waits. */
        CanTp_ClearRx(channel);
        CanTp_RequestOverflow(&flow, remainingUs, service);
    } else if (CanTp_FrameAvailable(index)) {
        (void)CanTp_SubmitFlow(&flow, service);
    } else if (remainingUs == 0u) {
        /* A WAIT request already reported the N_Br expiry. */
        CanTp_EndRx(channel, E_NOT_OK, service,
                    (status == CANTP_WAIT) ? CANTP_E_RX_COM
                                           : CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
    } else {
        channel->Receiver.Phase = CANTP_RX_BUFFER;
    }
#else
    (void)status;
    CanTp_EndRx(channel, E_NOT_OK, service, CANTP_E_COM);
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
}

/* BS counts CFs only. The maximum product is 255 * 63. BS zero
 * requires space for all remaining bytes, even for a 32-bit FF_DL.
 * @see SWS_CanTp_00082, SWS_CanTp_00325, SWS_CanTp_00224 */
static boolean CanTp_BlockFits(const CanTp_ReceptionType *rx, uint32 capacity)
{
    const uint32 bs = rx->Bs;
    return (capacity >= rx->RemainingBytes) ||
           ((bs != 0u) && (capacity >= (bs * rx->CfBytes)));
}

static void CanTp_NextBlock(CanTp_ChannelType *channel, uint32 capacity)
{
    if (CanTp_BlockFits(&channel->Receiver, capacity)) {
        CanTp_Flow(channel, CANTP_CTS, CANTP_SID_RX);
    } else {
        channel->Receiver.Phase = CANTP_RX_BUFFER;
    }
}

#if ((PDUR_TP_TX_ROUTE_COUNT) > 0) && ((LSDUR_TP_TX_ROUTE_COUNT) > 0)
/**
 * @brief Release an expired BUSY copy before the last N_Br poll.
 * @param[in] frame Valid local Tx N-PDU index needed for CTS or WAIT.
 * @note COPY has no lower confirmation to drain. SLOT leaves the N_Cs
 * failure due in channel order without freeing the next owner's frame.
 * @see SWS_CanTp_00224, SWS_CanTp_00341, SWS_CanTp_00280, SWS_CanTp_00248
 */
static void CanTp_ReleaseExpiredCopy(uint32 frame)
{
    for (uint32 i = 0u; i < CanTp_Runtime.Config->ChannelCount; ++i) {
        CanTp_ChannelType *owner = &CanTp_Runtime.Channels[i];
        CanTp_TransmissionType *sender = &owner->Sender;
        if (sender->Due && (sender->Phase == CANTP_TX_COPY) &&
            (owner->Tx.RemainingUs == 0u) &&
            (sender->Sdu->Link.DataFrame == frame)) {
            sender->Phase = CANTP_TX_SLOT;
            CanTp_Runtime.Frames[frame] = CANTP_FRAME_FREE;
            break;
        }
    }
}
#endif /* Configured Tx N-SDUs and Tx frames */

/* Query through the expiry tick. Count consecutive WAITs only and do
 * not poll while the lower layer owns a frame.
 * @see SWS_CanTp_00222, SWS_CanTp_00223, SWS_CanTp_00341,
 * SWS_CanTp_00362, SWS_CanTp_00364, SWS_CanTp_00366 */
void CanTp_ServiceRx(CanTp_ChannelType *channel)
{
    if (!channel->Receiver.Due) {
        return;
    }
    CanTp_ReceptionType *rx = &channel->Receiver;
    const CanTp_RxNSduType *sdu = rx->Sdu;
    const boolean expired = channel->Rx.RemainingUs == 0u;
    if (rx->Phase == CANTP_RX_BUFFER) {
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
        /* At the last poll a grant can still follow an inline OVFLW
         * confirmation from a later channel sharing this handle. */
        if (expired) {
            const uint32 frame = sdu->Link.FcSlot - 1u;
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
            if (CanTp_Runtime.Frames[frame] == CANTP_FRAME_BUSY) {
                CanTp_ReleaseExpiredCopy(frame);
            }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
            CanTp_DrainOverflow(frame);
            if (!rx->Due) {
                return; /* A hook retired or replaced the receiver. */
            }
        }
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
        const PduInfoType query = { 0 };
        PduLengthType capacity = 0u;
        const BufReq_ReturnType result =
            PduR_CanTpCopyRxData(sdu->Link.CallbackId, &query, &capacity);
        /* Cancellation or a restart clears Due even if the replacement
         * uses the same ECU row. Check after both synchronous callouts. */
        if (!rx->Due) {
            return;
        }
        if (result != BUFREQ_OK) {
            CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_MAIN, CANTP_E_COM);
        } else if (CanTp_BlockFits(rx, capacity)) {
            CanTp_Flow(channel, CANTP_CTS, CANTP_SID_MAIN);
        } else if (!expired) {
            /* Keep the original N_Br deadline. */
        } else if (sdu->WftMax == 0u) {
            CanTp_AbortAtWaitLimit(channel, CANTP_SID_MAIN,
                                   CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
        } else {
            CanTp_Report(CANTP_SID_MAIN, CANTP_E_CANTPNBR_TIMEOUT_OCCURRED);
            if (rx->Due) {
                CanTp_Flow(channel, CANTP_WAIT, CANTP_SID_MAIN);
            }
        }
    } else if (expired) {
        /* Notify PduR before main dispatches the timeout to Det. */
        rx->PendingTimeout = CanTp_RxTimeout(channel);
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_MAIN, 0u);
    } else {
        /* Await confirmation or the next CF. */
    }
}

Std_ReturnType CanTp_CancelReceive(PduIdType RxPduId)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, CANTP_SID_CANCEL_RX, CANTP_E_UNINIT)) {
        return E_NOT_OK;
    }
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_RxNSduType *sdu = &cfg->Rx.Items[i];
        if (sdu->Link.Id == RxPduId) {
            CanTp_ChannelType *channel =
                &CanTp_Runtime.Channels[sdu->Link.Channel];
            const CanTp_ReceptionType *rx = &channel->Receiver;
            /* Once CTS has started the final N_Cr, delivery is indivisible.
             * @see SWS_CanTp_00260, SWS_CanTp_00262, SWS_CanTp_00263 */
            if (rx->Sdu != sdu) {
                CanTp_Report(CANTP_SID_CANCEL_RX, CANTP_E_OPER_NOT_SUPPORTED);
            } else if ((CanTp_RxTimeout(channel) == 0u) &&
                       (rx->Phase != CANTP_RX_DELIVER) &&
                       ((rx->Phase != CANTP_RX_DATA) ||
                        (rx->RemainingBytes > rx->CfBytes))) {
                CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_CANCEL_RX, 0u);
                return E_OK;
            } else {
                /* Expired, delivering or already awaiting the final CF. */
            }
            return E_NOT_OK;
        }
    }
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    return Det_ReportError(CANTP_MODULE_ID, 0u, CANTP_SID_CANCEL_RX,
                           CANTP_E_INVALID_RX_ID);
#else
    return E_NOT_OK;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
}

/* Validate the entire first header before disturbing an active session.
 * The escape form is big endian and valid only above 4095 bytes.
 * @see SWS_CanTp_00033, SWS_CanTp_00350 */
static uint32 CanTp_FirstLength(const PduInfoType *pdu, uint32 offset)
{
    if (pdu->SduLength < 8u) {
        return 0u;
    }
    const uint8 *pci = &pdu->SduDataPtr[offset];
    const uint32 length = (((uint32)pci[0] & 0x0Fu) << 8u) | (uint32)pci[1];
    if (length != 0u) {
        return (length > CanTp_SfLimit(pdu->SduLength, offset != 0u)) ? length
                                                                      : 0u;
    }
    const uint32 extended = ((uint32)pci[2] << 24u) | ((uint32)pci[3] << 16u) |
                            ((uint32)pci[4] << 8u) | (uint32)pci[5];
    return (extended > 4095u) ? extended : 0u;
}

/* CAN_DL selects the PCI encoding. An escaped SF must require that DLC.
 * @see SWS_CanTp_00350, SWS_CanTp_00116 */
static uint32 CanTp_SingleLength(const CanTp_ConnectionType *link,
                                 const PduInfoType *pdu, uint32 offset)
{
    const uint32 size = pdu->SduLength;
    const uint32 pci = pdu->SduDataPtr[offset];
    if (size > 8u) {
        const uint32 length = pdu->SduDataPtr[offset + 1u];
        const uint32 used = (offset + 2u) + length;
        if ((pci != 0u) || (length <= (7u - offset)) || (used > size) ||
            (CanTp_WireBytes(used) != size)) {
            return 0u;
        }
        return length;
    }
    const uint32 available = size - (offset + 1u);
    return ((pci <= available) && (link->Padding || (pci == available))) ? pci
                                                                         : 0u;
}

/**
 * @brief Encode the generic session address for StartOfReception only.
 * @param[in] rx Non-null session borrowed for this call. Its saved
 * address and prefix also identify CF and reverse FC.
 * @param[out] items Caller-owned five-byte buffer borrowed until return.
 * Only the configured tuple width is written, in platform item order.
 * @see SWS_CanTp_00330, SWS_CanTp_00331, SWS_CanTp_00332
 */
static void CanTp_RxItems(const CanTp_ReceptionType *rx, uint8 *items)
{
    const CanTp_FormatType format = rx->Sdu->Link.Format;
    if (format == CANTP_EXTENDED) {
        CanTp_WriteItem(items, 2u, rx->Prefix);
    } else if (format == CANTP_MIXED) {
        items[0] = rx->Prefix;
    } else {
        CanTp_WriteItem(items, 2u, rx->Address & 0xFFu);
        CanTp_WriteItem(&items[2], 2u, rx->Address >> 8u);
        if (format == CANTP_MIXED29BIT) {
            items[4] = rx->Prefix;
        }
    }
}

/* The FF preview is borrowed only for StartOfReception. Copy the
 * payload exactly once after acceptance. Refusal owns no upper buffer.
 * @see SWS_CanTp_00079, SWS_CanTp_00329, SWS_CanTp_00081,
 * SWS_CanTp_00318, SWS_CanTp_00353, SWS_CanTp_00339 */
static void CanTp_Offer(CanTp_ChannelType *channel, PduInfoType *data,
                        uint32 total)
{
    CanTp_ReceptionType *rx = &channel->Receiver;
    const CanTp_ConnectionType *link = &rx->Sdu->Link;
    const boolean first = total > data->SduLength;
    PduLengthType capacity = 0u;
    const BufReq_ReturnType offer =
        PduR_CanTpStartOfReception(link->CallbackId, data, total, &capacity);
    if (first && (offer == BUFREQ_E_OVFL)) {
        if (link->FcSlot != 0u) {
            CanTp_Flow(channel, CANTP_OVFL, CANTP_SID_RX);
        } else {
            /* A physical SF-only route has no reverse N-PDU. A refused
             * FF still owns no upper buffer or confirmation timer.
             * @see ECUC_CanTp_00259, SWS_CanTp_00229 */
            CanTp_ClearRx(channel);
            CanTp_Report(CANTP_SID_RX, CANTP_E_COM);
        }
        return;
    }
    if (offer != BUFREQ_OK) {
        CanTp_ClearRx(channel);
        return;
    }
    data->MetaDataPtr = NULL_PTR;
    if ((first && (link->FcSlot == 0u)) || (capacity < data->SduLength) ||
        (total > link->Length)) {
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_RX, CANTP_E_COM);
        return;
    }
    if (PduR_CanTpCopyRxData(link->CallbackId, data, &capacity) != BUFREQ_OK) {
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_RX, CANTP_E_COM);
    } else if (!first) {
        CanTp_EndRx(channel, E_OK, CANTP_SID_RX, 0u);
    } else {
        rx->RemainingBytes = total - data->SduLength;
        rx->Sequence = 1u;
        CanTp_NextBlock(channel, capacity);
    }
}

/* Restart only the same N_AI without frame metadata. A dynamic ID permits
 * event reporting but never replacement. Mixed also matches N_AE.
 * @see SWS_CanTp_00124, SWS_CanTp_00337, SWS_CanTp_00166, SWS_CanTp_00093 */
static void CanTp_StartRx(uint32 index, const PduInfoType *pdu, uint32 offset,
                          Can_IdType address)
{
    const CanTp_RxNSduType *sdu = &CanTp_Runtime.Config->Rx.Items[index];
    const CanTp_ConnectionType *link = &sdu->Link;
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[link->Channel];
    CanTp_ReceptionType *rx = &channel->Receiver;
    const boolean first = pdu->SduDataPtr[offset] >= 0x10u;
    const uint32 total = first ? CanTp_FirstLength(pdu, offset)
                               : CanTp_SingleLength(link, pdu, offset);
    const uint8 prefix = (offset != 0u) ? pdu->SduDataPtr[0] : 0u;
    const boolean same = channel->Rx.Active && (rx->Sdu == sdu) &&
                         (rx->Phase != CANTP_RX_DELIVER) &&
                         (prefix == rx->Prefix) && (address == rx->Address);
    const uint8 timeout = same ? CanTp_RxTimeout(channel) : 0u;
    /* Snapshot the live session before calling Det. A complete short SF
     * can be unexpected even though missing padding prevents a restart.
     * @see SWS_CanTp_00345, SWS_CanTp_00381, SWS_CanTp_00380 */
    if (!first && link->Padding && (pdu->SduLength < 8u)) {
        CanTp_Report(CANTP_SID_RX, CANTP_E_PADDING);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
        CanTp_ReportSecurityEvent(CANTP_SEV_PADDING);
        if ((total != 0u) && same && (timeout == 0u)) {
            CanTp_ReportSecurityEvent(CANTP_SEV_UNEXP_PDU);
        }
#endif /* Enabled security event references */
        return;
    }
    if (total == 0u) {
        return;
    }
    if (first && link->Functional) {
        CanTp_Report(CANTP_SID_RX, CANTP_E_INVALID_TATYPE);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
        /* Only a valid incoming FF qualifies, never a local Tx rejection.
         * @see SWS_CanTp_00383 */
        CanTp_ReportSecurityEvent(CANTP_SEV_INVALID_TATYPE);
#endif /* Enabled security event references */
        return;
    }
    if (channel->Rx.Active) {
        /* A same-address restart must fail the old reception now.
         * Keep its timeout for main dispatch outside any Det hook.
         * @see SWS_CanTp_00124, SWS_CanTp_00311, SWS_CanTp_00313 */
        if (!same || (pdu->MetaDataPtr != NULL_PTR)) {
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
            /* Leave the original N_Cr and block state untouched.
             * @see SWS_CanTp_00337, SWS_CanTp_00380 */
            if (same && (timeout == 0u)) {
                CanTp_ReportSecurityEvent(CANTP_SEV_UNEXP_PDU);
            }
#endif /* Enabled security event references */
            return;
        }
        if (timeout != 0u) {
            rx->PendingTimeout = timeout;
        }
        const boolean report = timeout == 0u;
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        /* EndRx clears the channel before notifying PduR and Det. The
         * validated replacement already owns its parameters. Preserve
         * any outer reservation across nested synchronous callbacks.
         * @see SWS_CanTp_00303, SWS_CanTp_00304 */
        CanTp_ParametersType *parameters = &CanTp_Runtime.Parameters[index];
        const boolean restarting = parameters->Restarting;
        parameters->Restarting = TRUE;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_RX, report ? CANTP_E_COM : 0u);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
        /* Keep the replacement's parameter reservation across IdsM.
         * @see SWS_CanTp_00380 */
        if (report) {
            CanTp_ReportSecurityEvent(CANTP_SEV_UNEXP_PDU);
        }
#endif /* Enabled security event references */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
        parameters->Restarting = restarting;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
        if (channel->Rx.Active) {
            return;
        }
    }
    channel->Rx.Active = TRUE;
    rx->Sdu = sdu;
    /* Use one pair for capacity, all FCs and every block reload.
     * @see SWS_CanTp_00067, SWS_CanTp_00338 */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
    rx->Bs = CanTp_Runtime.Parameters[index].Bs;
    rx->STmin = CanTp_Runtime.Parameters[index].STmin;
#else
    rx->Bs = sdu->Bs;
    rx->STmin = sdu->STmin;
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */
    rx->Prefix = prefix;
    rx->Address = address;
    uint32 header = offset + ((pdu->SduLength > 8u) ? 2u : 1u);
    uint32 length = total;
    if (first) {
        header = offset + ((total > 4095u) ? 6u : 2u);
        length = pdu->SduLength - header;
        rx->CfBytes = pdu->SduLength - (offset + 1u);
        /* SF-only routes have no configured N_Br or N_Ar. */
        if (link->FcSlot != 0u) {
            CanTp_ArmRx(channel, CANTP_RX_DELIVER, sdu->NbrUs - sdu->NarUs);
        }
    }
    PduInfoType data = { .SduDataPtr = &pdu->SduDataPtr[header],
                         .SduLength = length };
    uint8 items[5];
    if (link->Generic) {
        CanTp_RxItems(rx, items);
        data.MetaDataPtr = items;
    }
    CanTp_Offer(channel, &data, total);
}

/**
 * @brief End the reception once and report each independent CF error.
 *
 * @param[in,out] channel Non-null active receiver borrowed for this call.
 *     PduR may reuse the channel during the failure indication.
 * @param[in] gap Forward SN distance modulo 16. Zero means in order.
 * @param[in] padding TRUE for a short final CF requiring padding.
 * @see SWS_CanTp_00314, SWS_CanTp_00346, SWS_CanTp_00229,
 *     SWS_CanTp_00367, SWS_CanTp_00368, SWS_CanTp_00376, SWS_CanTp_00382
 */
static void CanTp_RejectCf(CanTp_ChannelType *channel, uint32 gap,
                           boolean padding)
{
    CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_RX, 0u);
    if (gap != 0u) {
        /* A small forward gap suggests loss, a stale SN reordering. */
        CanTp_Report(CANTP_SID_RX,
                     (gap < 8u) ? CANTP_E_DROPPED_CONSECUTIVE_FRAMES_DETECTED
                                : CANTP_E_SWAPPED_CONSECUTIVE_FRAMES_RECEIVED);
    }
    if (padding) {
        CanTp_Report(CANTP_SID_RX, CANTP_E_PADDING);
    }
    CanTp_Report(CANTP_SID_RX, CANTP_E_COM);
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
    if (gap != 0u) {
        CanTp_ReportSecurityEvent(CANTP_SEV_WRONG_SN);
    }
    if (padding) {
        CanTp_ReportSecurityEvent(CANTP_SEV_PADDING);
    }
#endif /* Enabled security event references */
}

/* Derive every CF length from the first CAN_DL. Incorrect DLC is
 * ignored without restarting N_Cr. A short padded final CF aborts.
 * @see SWS_CanTp_00333, SWS_CanTp_00346, SWS_CanTp_00314,
 * SWS_CanTp_00269, SWS_CanTp_00271, SWS_CanTp_00312, SWS_CanTp_00166 */
static void CanTp_Consecutive(const CanTp_RxNSduType *sdu,
                              const PduInfoType *pdu, uint32 offset,
                              Can_IdType address)
{
    const CanTp_ConnectionType *link = &sdu->Link;
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[link->Channel];
    CanTp_ReceptionType *rx = &channel->Receiver;
    /* A late CF cannot replace a pending timeout with an SN error. */
    if ((rx->Sdu != sdu) || (rx->Phase == CANTP_RX_DELIVER) ||
        (CanTp_RxTimeout(channel) != 0u) ||
        ((offset != 0u) && (pdu->SduDataPtr[0] != rx->Prefix))) {
        return;
    }
    if (address != rx->Address) {
        return;
    }
    const uint32 sn = (uint32)pdu->SduDataPtr[offset] & 0x0Fu;
    const uint32 gap = ((sn + 16u) - rx->Sequence) & 0x0Fu;
    /* After CTS the remaining length identifies the final CF slot,
     * independently of the received SN. */
    const boolean last = rx->RemainingBytes <= rx->CfBytes;
    const boolean padding = (rx->Phase == CANTP_RX_DATA) && last &&
                            link->Padding && (pdu->SduLength < 8u);
    if ((gap != 0u) || padding) {
        CanTp_RejectCf(channel, gap, padding);
        return;
    }
    /* Check SN across block boundaries, but never copy before CTS
     * confirmation. A repeated CF cannot escape validation while the
     * receiver waits for a buffer or a frame handle.
     * @see SWS_CanTp_00057, SWS_CanTp_00314 */
    if (rx->Phase != CANTP_RX_DATA) {
        return;
    }
    const uint32 count = last ? rx->RemainingBytes : rx->CfBytes;
    const uint32 start = offset + 1u;
    const uint32 used = start + count;
    const uint32 size =
        (link->Padding && (used < 8u)) ? 8u : CanTp_WireBytes(used);
    if (pdu->SduLength != size) {
        return;
    }
    const boolean boundary = !last && (rx->BlockLeft == 1u);
    const uint32 budget = boundary ? (sdu->NbrUs - sdu->NarUs) : sdu->NcrUs;
    CanTp_ArmRx(channel, CANTP_RX_DELIVER, last ? 0u : budget);
    const PduInfoType data = { .SduDataPtr = &pdu->SduDataPtr[start],
                               .SduLength = count };
    PduLengthType capacity = 0u;
    if (PduR_CanTpCopyRxData(link->CallbackId, &data, &capacity) != BUFREQ_OK) {
        CanTp_EndRx(channel, E_NOT_OK, CANTP_SID_RX, CANTP_E_COM);
        return;
    }
    if (last) {
        CanTp_EndRx(channel, E_OK, CANTP_SID_RX, 0u);
        return;
    }
    rx->RemainingBytes -= count;
    rx->Sequence = (uint8)(((uint32)rx->Sequence + 1u) & 0x0Fu);
    if (rx->BlockLeft != 0u) {
        --rx->BlockLeft;
    }
    if (boundary) {
        CanTp_NextBlock(channel, capacity);
    } else {
        rx->Phase = CANTP_RX_DATA;
    }
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */

/* A Tx-only N-SDU may still have a reverse Rx frame. Validate frame
 * callbacks independently of the upper data direction.
 * @see SWS_CanTp_00078 */
void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, CANTP_SID_RX, CANTP_E_UNINIT)) {
        return;
    }
    if (CanTp_Invalid(RxPduId >= cfg->RxFrames.Count, CANTP_SID_RX,
                      CANTP_E_INVALID_RX_ID)) {
        return;
    }
    const CanTp_FrameType *frame = &cfg->RxFrames.Items[RxPduId];
    if (CanTp_Invalid(
            (PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
                (frame->CanId32 && (PduInfoPtr->MetaDataPtr == NULL_PTR)),
            CANTP_SID_RX, CANTP_E_PARAM_POINTER)) {
        return;
    }
    const uint32 size = PduInfoPtr->SduLength;
    if ((size == 0u) || (size > frame->Length) || (size > 64u) ||
        (size != CanTp_WireBytes(size))) {
        return;
    }
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
    CanTp_ReceiveFlow(RxPduId, PduInfoPtr);
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* CanIf selects the frame. Only the two low octets select a peer
     * on a shared dynamic handle. Do not infer presence from their value.
     * @see SWS_CanTp_00330, SWS_CanTp_00333 */
    const Can_IdType address =
        frame->CanId32 ? (CanTp_ReadItem(PduInfoPtr->MetaDataPtr, 4u) & 0xFFFFu)
                       : 0u;
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if ((link->DataFrame != RxPduId) ||
            (frame->CanId32 && !link->Generic &&
             (address != CanTp_ConfiguredPair(link)))) {
            continue;
        }
        if (CanTp_MatchPrefix(link, PduInfoPtr->SduDataPtr[0])) {
            const uint32 offset = CanTp_HasPrefix(link->Format) ? 1u : 0u;
            if (size <= offset) {
                return;
            }
            const uint8 pci = PduInfoPtr->SduDataPtr[offset];
            /* An unprefixed row can precede a data route whose address
             * occupies this byte. Only a data PCI consumes the frame.
             * @see SWS_CanTp_00328, SWS_CanTp_00284, SWS_CanTp_00095 */
            if (pci >= 0x30u) {
                continue;
            }
            if (pci < 0x20u) {
                CanTp_StartRx(i, PduInfoPtr, offset, address);
            } else {
                CanTp_Consecutive(&cfg->Rx.Items[i], PduInfoPtr, offset,
                                  address);
            }
            break;
        }
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

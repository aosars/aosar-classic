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
 * @file CanTp_Tx.c
 * @brief Transmit transport data and dispatch data and FC confirmations.
 */

#include "CanTp.h"
#include "CanTp_Config.h"
#include "CanTp_Internal.h"
#include "Can_GeneralTypes.h"
#include "ComStack_Types.h"
#include "LSduR_CanTp.h"
#include "PduR_CanTp.h"
#include "Std_Types.h"

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
_Static_assert((LSDUR_TP_TX_ROUTE_COUNT) > 0, "Missing transport Tx frames");
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
/* A one-based dense row fits all 65536 handles plus the empty sentinel.
 * It also indexes the pending pool independently of sparse TxPduIds. */
static uint32 CanTp_FindSender(PduIdType id, uint8 service)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, service, CANTP_E_UNINIT)) {
        return 0u;
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        if (cfg->Tx.Items[i].Link.Id == id) {
            return i + 1u;
        }
    }
    return 0u;
}

/* Only generic connections read metadata from the borrowed descriptor.
 * Retain just the encoded address. @see SWS_CanTp_00299, SWS_CanTp_00334 */
static boolean CanTp_Address(CanTp_TxRequestType *request,
                             const CanTp_ConnectionType *link,
                             const CanTp_FrameType *frame,
                             const PduInfoType *pdu)
{
    uint32 prefix = 0u;
    Can_IdType id = frame->CanId;
    if (link->Generic) {
        const uint8 *items = pdu->MetaDataPtr;
        if (CanTp_Invalid(items == NULL_PTR, CANTP_SID_TX,
                          CANTP_E_PARAM_POINTER)) {
            return FALSE;
        }
        if (frame->CanId32) {
            const uint32 source = CanTp_ReadItem(items, 2u);
            const uint32 target = CanTp_ReadItem(&items[2], 2u);
            if ((source > 255u) || (target > 255u)) {
                return FALSE;
            }
            id = (id & 0xFFFF0000u) | (target << 8u) | source;
            if (link->Format == CANTP_MIXED29BIT) {
                prefix = items[4];
            }
        } else if (link->Format == CANTP_EXTENDED) {
            prefix = CanTp_ReadItem(items, 2u);
        } else {
            prefix = items[0];
        }
    } else {
        /* Specific connections use only ECU fields. Freeze the pair
         * with the request, including when it waits for a slot.
         * @see ECUC_CanTp_00302, SWS_CanTp_00335 */
        prefix = (link->Format == CANTP_EXTENDED) ? link->NTa.Value
                                                  : link->NAe.Value;
        if (frame->CanId32) {
            id = (id & 0xFFFF0000u) | CanTp_ConfiguredPair(link);
        }
    }
    if (prefix > 255u) {
        return FALSE;
    }
    request->CanId = id;
    request->Prefix = (uint8)prefix;
    return TRUE;
}

/* A newly admitted or promoted request starts its first copy budget
 * without inheriting credit, timing or a due tick from the old SDU.
 * @see SWS_CanTp_00167, SWS_CanTp_00386 */
static void CanTp_Start(CanTp_ChannelType *channel, const CanTp_TxNSduType *sdu,
                        const CanTp_TxRequestType *request,
                        CanTp_TxPhaseType phase)
{
    const CanTp_TransmissionType sender = { .Sdu = sdu,
                                            .Phase = phase,
                                            .RemainingBytes = request->Length,
                                            .CanId = request->CanId,
                                            .Prefix = request->Prefix };
    channel->Sender = sender;
    channel->Tx.Active = TRUE;
    channel->Tx.RemainingUs = sdu->NcsUs;
}

#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
/* Return the owning link for removal, or the empty tail for insertion.
 * At most one entry per row can be linked. No callback may intervene
 * between lookup and mutation on the serial task. */
static uint32 *CanTp_QueueLink(CanTp_ChannelType *channel, uint32 row)
{
    uint32 *link = &channel->First;
    while ((*link != 0u) && (*link != row)) {
        link = &CanTp_Runtime.Pending[*link - 1u].Next;
    }
    return link;
}

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/**
 * @brief Check for a final N_Br poll on a promoted request's frame.
 * @param[in] frame Valid local Tx N-PDU index.
 * @retval TRUE A receiver still needs its last poll on this handle.
 * @retval FALSE No such poll remains in the current main tick.
 * @note Aging marks active receivers due before dispatch. Cancellation,
 * replacement and FC submission clear the mark on the serial task.
 * @see SWS_CanTp_00224, SWS_CanTp_00341, SWS_CanTp_00248
 */
static boolean CanTp_FinalFlowDue(PduIdType frame)
{
    boolean due = FALSE;
    for (uint32 i = 0u; i < CanTp_Runtime.Config->ChannelCount; ++i) {
        const CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
        const CanTp_ReceptionType *rx = &channel->Receiver;
        if (rx->Due && (rx->Phase == CANTP_RX_BUFFER) &&
            (channel->Rx.RemainingUs == 0u) &&
            (rx->Sdu->Link.FcSlot == ((uint32)frame + 1u))) {
            due = TRUE;
            break;
        }
    }
    return due;
}
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */

/* Keep a submitted slot reserved through late confirmation. A sender
 * waiting for FC, separation or a slot owns no lower resource.
 * rejectedPci is the first byte of a complete rejected FC PCI, or
 * zero. Copy it before callbacks can reuse the incoming frame.
 * @see SWS_CanTp_00075, SWS_CanTp_00229, SWS_CanTp_00248 */
static void CanTp_Release(CanTp_ChannelType *channel, Std_ReturnType result,
                          uint8 service, uint8 error, uint8 rejectedPci)
{
    const boolean overflow = rejectedPci == 0x32u;
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
    /* The FC type nibble has already been checked. FS 3..15 are
     * reserved. Capture the cause before retiring this sender. */
    const boolean invalidFs = rejectedPci > 0x32u;
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING && CANTP_SECURITY_EVENT_REFS */
    const CanTp_TransmissionType idle = { 0 };
    const CanTp_ConnectionType *link = &channel->Sender.Sdu->Link;
    if (channel->Sender.Phase == CANTP_TX_COPY) {
        CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_FREE;
    }
    channel->Tx.Active = FALSE;
    channel->Tx.RemainingUs = 0u;
    channel->Sender = idle;
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    const boolean nested = channel->Dispatching;
    channel->Dispatching = TRUE;
    /* Reserve the oldest request before hooks can submit or cancel.
     * Its first copy waits for the previous owner's notification.
     * @see SWS_CanTp_00386 */
    if (channel->First != 0u) {
        const uint32 index = channel->First - 1u;
        const CanTp_PendingType *entry = &CanTp_Runtime.Pending[index];
        channel->First = entry->Next;
        CanTp_Start(channel, &CanTp_Runtime.Config->Tx.Items[index],
                    &entry->Request, CANTP_TX_PROMOTED);
    }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    if (error != 0u) {
        /* Missing padding does not invalidate a complete FC status.
         * Report both causes before the single protocol abort.
         * @see SWS_CanTp_00349, SWS_CanTp_00369, SWS_CanTp_00229 */
        const boolean padding = error == CANTP_E_PADDING;
        if (padding) {
            CanTp_Report(service, CANTP_E_PADDING);
        }
        if (overflow) {
            CanTp_Report(service, CANTP_E_FC_OVERFLOW_RECEIVED);
        }
        CanTp_Report(service, padding ? CANTP_E_COM : error);
        if ((error == CANTP_E_CANTPNAS_TIMEOUT_OCCURRED) ||
            (error == CANTP_E_CANTPNBS_TIMEOUT_OCCURRED) ||
            (error == CANTP_E_CANTPNCS_TIMEOUT_OCCURRED)) {
            CanTp_Report(service, CANTP_E_TX_COM);
        }
    }
#if ((CANTP_ENABLE_SECURITY_EVENT_REPORTING) == STD_ON) && \
    defined(CANTP_SECURITY_EVENT_REFS)
    /* The successor is reserved but cannot start a copy during IdsM.
     * A complete FS remains meaningful even when padding failed. Copy
     * errors share E_COM but have no rejected PCI.
     * @see SWS_CanTp_00377, SWS_CanTp_00378, SWS_CanTp_00379 */
    if (overflow) {
        CanTp_ReportSecurityEvent(CANTP_SEV_NO_BUFFER);
    } else if (invalidFs) {
        CanTp_ReportSecurityEvent(CANTP_SEV_INVALID_FS);
    } else if (error == CANTP_E_CANTPNBS_TIMEOUT_OCCURRED) {
        CanTp_ReportSecurityEvent(CANTP_SEV_TIMEOUT_BS);
    } else {
        /* No report for other terminal results. */
    }
#endif /* CANTP_ENABLE_SECURITY_EVENT_REPORTING && CANTP_SECURITY_EVENT_REFS */
    PduR_CanTpTxConfirmation(link->CallbackId, result);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    channel->Dispatching = nested;
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
}

/* Write the PCI in network order. The remaining byte count still holds
 * the complete SDU length until the first successful upper copy.
 * @see SWS_CanTp_00225, SWS_CanTp_00231, SWS_CanTp_00232, SWS_CanTp_00354 */
static uint32 CanTp_EncodeHeader(const CanTp_TransmissionType *sender,
                                 uint32 frameBytes, uint8 *bytes)
{
    const uint32 length = sender->RemainingBytes;
    const boolean prefix = CanTp_HasPrefix(sender->Sdu->Link.Format);
    const uint32 start = prefix ? 1u : 0u;
    uint8 *pci = &bytes[start];
    if (prefix) {
        bytes[0] = sender->Prefix;
    }
    if (sender->Consecutive) {
        pci[0] = (uint8)(0x20u | sender->Sequence);
        return start + 1u;
    }
    if (length <= (7u - start)) {
        pci[0] = (uint8)length;
        return start + 1u;
    }
    if (length <= CanTp_SfLimit(frameBytes, prefix)) {
        pci[0] = 0u;
        pci[1] = (uint8)length;
        return start + 2u;
    }
    if (length <= 4095u) {
        pci[0] = (uint8)(0x10u | (length >> 8u));
        pci[1] = (uint8)length;
        return start + 2u;
    }
    pci[0] = 0x10u;
    pci[1] = 0u;
    pci[2] = (uint8)(length >> 24u);
    pci[3] = (uint8)(length >> 16u);
    pci[4] = (uint8)(length >> 8u);
    pci[5] = (uint8)length;
    return start + 6u;
}

/* Fetch exactly one frame. A BUSY result consumes neither data nor block
 * credit. The first attempt and all retries share one N_Cs deadline.
 * @see SWS_CanTp_00086, SWS_CanTp_00272, SWS_CanTp_00184,
 * SWS_CanTp_00335, SWS_CanTp_00343, SWS_CanTp_00351 */
static void CanTp_SendFrame(CanTp_ChannelType *channel, uint8 service)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    CanTp_TransmissionType *sender = &channel->Sender;
    const CanTp_TxNSduType *sdu = sender->Sdu;
    const CanTp_ConnectionType *link = &sdu->Link;
    const CanTp_FrameType *frame = &cfg->TxFrames.Items[link->DataFrame];
    uint8 bytes[64];
    const uint32 start = CanTp_EncodeHeader(sender, frame->Length, bytes);
    const uint32 room = (uint32)frame->Length - start;
    const uint32 length =
        (sender->RemainingBytes < room) ? sender->RemainingBytes : room;
    const PduInfoType segment = { .SduDataPtr = &bytes[start],
                                  .SduLength = length };
    PduLengthType available = 0u;
    const BufReq_ReturnType copy =
        PduR_CanTpCopyTxData(link->CallbackId, &segment, NULL_PTR, &available);
    if ((sender->Sdu != sdu) || (sender->Phase != CANTP_TX_COPY) ||
        (copy == BUFREQ_E_BUSY)) {
        return;
    }
    if (copy != BUFREQ_OK) {
        CanTp_Release(channel, E_NOT_OK, service, CANTP_E_COM, 0u);
        return;
    }
    const uint32 used = start + length;
    const uint32 size =
        (link->Padding && (used < 8u)) ? 8u : CanTp_WireBytes(used);
    for (uint32 i = used; i < size; ++i) {
        bytes[i] = cfg->PaddingByte;
    }
    uint8 item[4];
    PduInfoType pdu = { .SduDataPtr = bytes, .SduLength = size };
    if (frame->CanId32) {
        CanTp_WriteItem(item, 4u, sender->CanId);
        pdu.MetaDataPtr = item;
    }
    /* A passive CanIf can confirm inline. Publish the segment first and
     * never touch a replacement transfer after a successful submission. */
    sender->RemainingBytes -= length;
    sender->Phase = CANTP_TX_CONFIRM;
    channel->Tx.RemainingUs = sdu->NasUs;
    if (LSduR_CanTpTransmit(frame->LSduRId, &pdu) != E_OK) {
        CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_FREE;
        if ((sender->Sdu == sdu) && (sender->Phase == CANTP_TX_CONFIRM)) {
            CanTp_Release(channel, E_NOT_OK, service, CANTP_E_COM, 0u);
        }
    }
}

/* Both phases need a slot. Only a dequeued SDU retains first-copy
 * eligibility while blocked, including on the final N_Cs tick. */
static boolean CanTp_WaitsForSlot(CanTp_TxPhaseType phase)
{
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    return (phase == CANTP_TX_SLOT) || (phase == CANTP_TX_PROMOTED);
#else
    return phase == CANTP_TX_SLOT;
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
}

/* A retry owns its frame. New segments, including inline successors,
 * must acquire theirs before copying. A blocked slot and a BUSY copy
 * both keep the original N_Cs budget. Never submit another segment
 * from inside a lower call or its completion hooks.
 * @see SWS_CanTp_00386, SWS_CanTp_00343, SWS_CanTp_00087, SWS_CanTp_00248 */
static void CanTp_Dispatch(CanTp_ChannelType *channel, uint8 service)
{
    channel->Dispatching = TRUE;
    if (channel->Sender.Phase == CANTP_TX_COPY) {
        CanTp_SendFrame(channel, service);
    }
    CanTp_TransmissionType *sender = &channel->Sender;
    while (channel->Tx.Active && CanTp_WaitsForSlot(sender->Phase) &&
           CanTp_FrameAvailable(sender->Sdu->Link.DataFrame)) {
        const PduIdType frame = sender->Sdu->Link.DataFrame;
#if ((CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON) && \
    ((PDUR_TP_RX_ROUTE_COUNT) > 0)
        /* Recheck after callbacks and on each tick until the first copy.
         * WAIT may restart N_Br for just one tick. Frame availability
         * above covers FC already submitted by an earlier channel.
         * @see SWS_CanTp_00341, SWS_CanTp_00224, SWS_CanTp_00248 */
        if ((sender->Phase == CANTP_TX_PROMOTED) && CanTp_FinalFlowDue(frame)) {
            break;
        }
#endif /* Pending Tx and configured Rx N-SDUs */
        CanTp_Runtime.Frames[frame] = CANTP_FRAME_BUSY;
        sender->Phase = CANTP_TX_COPY;
        CanTp_SendFrame(channel, service);
    }
    channel->Dispatching = FALSE;
}

/* Cancellation, FC errors and timeouts can dispatch after notification. */
static void CanTp_Abort(CanTp_ChannelType *channel, uint8 service, uint8 error,
                        uint8 rejectedPci)
{
    CanTp_Release(channel, E_NOT_OK, service, error, rejectedPci);
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    if (channel->Tx.Active && !channel->Dispatching) {
        CanTp_Dispatch(channel, service);
    }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
}

Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    const uint32 row = CanTp_FindSender(TxPduId, CANTP_SID_TX);
    if (CanTp_Invalid(row == 0u, CANTP_SID_TX, CANTP_E_INVALID_TX_ID)) {
        return E_NOT_OK;
    }
    if (CanTp_Invalid(PduInfoPtr == NULL_PTR, CANTP_SID_TX,
                      CANTP_E_PARAM_POINTER)) {
        return E_NOT_OK;
    }
    const CanTp_TxNSduType *sender = &CanTp_Runtime.Config->Tx.Items[row - 1u];
    const CanTp_ConnectionType *link = &sender->Link;
    const CanTp_FrameType *frame =
        &CanTp_Runtime.Config->TxFrames.Items[link->DataFrame];
    const uint32 length = PduInfoPtr->SduLength;
    if ((frame->Length < 8u) || (frame->Length > 64u)) {
        return E_NOT_OK;
    }
    if (length > CanTp_SfLimit(frame->Length, CanTp_HasPrefix(link->Format))) {
        if (link->Functional) {
            CanTp_Report(CANTP_SID_TX, CANTP_E_INVALID_TATYPE);
            return E_NOT_OK;
        }
        if (link->FcSlot == 0u) {
            return E_NOT_OK;
        }
    }
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[link->Channel];
    if ((length == 0u) || (length > link->Length)) {
        return E_NOT_OK;
    }
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    uint32 *tail = NULL_PTR;
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    if (channel->Tx.Active) {
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
        /* A busy N-PDU does not prevent queueing on an active channel.
         * @see SWS_CanTp_00206, SWS_CanTp_00384, SWS_CanTp_00387 */
        tail = CanTp_QueueLink(channel, row);
        if ((channel->Sender.Sdu == sender) || (*tail != 0u)) {
            return E_NOT_OK;
        }
#else
        /* @see SWS_CanTp_00123, SWS_CanTp_00389 */
        return E_NOT_OK;
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    } else if (!CanTp_FrameAvailable(link->DataFrame)) {
        return E_NOT_OK;
    } else {
        /* Immediate submission can acquire the slot after validation. */
    }
    CanTp_TxRequestType request = { .Length = length };
    if (!CanTp_Address(&request, link, frame, PduInfoPtr)) {
        return E_NOT_OK;
    }
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    if (tail != NULL_PTR) {
        /* Publish only the complete request, never borrowed pointers.
         * @see SWS_CanTp_00385, SWS_CanTp_00388 */
        CanTp_PendingType *entry = &CanTp_Runtime.Pending[row - 1u];
        entry->Request = request;
        entry->Next = 0u;
        *tail = row;
        return E_OK;
    }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    CanTp_Start(channel, sender, &request, CANTP_TX_SLOT);
    /* A cancelled copy may resubmit the same ID with either queue
     * setting. Leave it in SLOT for the outer dispatch. Check before
     * calling to avoid indirect recursion (MISRA C:2025 R17.2).
     * @see SWS_CanTp_00256, SWS_CanTp_00086 */
    if (!channel->Dispatching) {
        CanTp_Dispatch(channel, CANTP_SID_TX);
    }
    return E_OK;
}

/* A first attempt may use the last N_Cs tick only if STmin is met.
 * A promoted SDU has no preceding CF and starts with zero separation. */
static boolean CanTp_FirstAttemptDue(const CanTp_TransmissionType *sender)
{
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
    if (sender->Phase == CANTP_TX_PROMOTED) {
        return TRUE;
    }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    return (sender->Phase == CANTP_TX_GAP) &&
           (sender->AgeUs >= sender->SeparationUs);
}

Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId)
{
    const uint32 row = CanTp_FindSender(TxPduId, CANTP_SID_CANCEL);
    if (CanTp_Invalid(row == 0u, CANTP_SID_CANCEL, CANTP_E_INVALID_TX_ID)) {
        return E_NOT_OK;
    }
    const CanTp_TxNSduType *sender = &CanTp_Runtime.Config->Tx.Items[row - 1u];
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[sender->Link.Channel];
    if (channel->Sender.Sdu != sender) {
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
        uint32 *link = CanTp_QueueLink(channel, row);
        if (*link != 0u) {
            if (!sender->Tc) {
                return E_NOT_OK;
            }
            /* Unlink before notifying. This ID owns no frame or timer.
             * @see SWS_CanTp_00255, SWS_CanTp_00256 */
            *link = CanTp_Runtime.Pending[row - 1u].Next;
            PduR_CanTpTxConfirmation(sender->Link.CallbackId, E_NOT_OK);
            return E_OK;
        }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
        /* A known idle handle is a runtime error even with DET off.
         * @see SWS_CanTp_00254 */
        CanTp_Report(CANTP_SID_CANCEL, CANTP_E_OPER_NOT_SUPPORTED);
        return E_NOT_OK;
    }
    /* Preserve an expired deadline even if STmin still blocks the CF.
     * Main clears Due before an eligible first copy, which remains
     * cancellable even when a one-tick N_Cs has counted down to zero.
     * @see SWS_CanTp_00361, SWS_CanTp_00363, SWS_CanTp_00365 */
    if (!sender->Tc ||
        (channel->Sender.Due && (channel->Tx.RemainingUs == 0u) &&
         !CanTp_FirstAttemptDue(&channel->Sender))) {
        return E_NOT_OK;
    }
    CanTp_Abort(channel, CANTP_SID_CANCEL, 0u, 0u);
    return E_OK;
}

/* Start N_Cs at CTS or the preceding in-block CF confirmation. Any
 * remaining STmin, slot contention and BUSY retries share that budget.
 * @see ISO 15765-2:2024 Table 22, SWS_CanTp_00167, ECUC_CanTp_00265 */
static void CanTp_GrantCf(CanTp_ChannelType *channel)
{
    channel->Sender.Phase = CANTP_TX_GAP;
    channel->Tx.RemainingUs = channel->Sender.Sdu->NcsUs;
}

/* A frame may also carry a receiver's FC. Acquire it before consuming
 * Com's frozen payload. Leave inline submissions to the outer dispatch.
 * @see SWS_CanTp_00167, SWS_CanTp_00248 */
static void CanTp_TrySendFrame(CanTp_ChannelType *channel, uint8 service)
{
    if (channel->Sender.Phase == CANTP_TX_GAP) {
        channel->Sender.Phase = CANTP_TX_SLOT;
    }
    if (!channel->Dispatching) {
        CanTp_Dispatch(channel, service);
    }
}

/* Complete one lower frame. Never chain the next CF from confirmation,
 * even when the lower layer returns the result synchronously.
 * @see SWS_CanTp_00315, SWS_CanTp_00355, SWS_CanTp_00090 */
static void CanTp_ConfirmData(CanTp_ChannelType *channel, Std_ReturnType result)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    if (channel->Tx.RemainingUs == 0u) {
        /* The result releases the frame only. Leave the failure and
         * diagnostics to the due main tick, outside the calling hook. */
        sender->Phase = CANTP_TX_DRAINED;
    } else if ((result != E_OK) || (sender->RemainingBytes == 0u)) {
        if (result == E_OK) {
            CanTp_Release(channel, E_OK, CANTP_SID_CONFIRM, 0u, 0u);
        } else {
            CanTp_Release(channel, E_NOT_OK, CANTP_SID_CONFIRM, CANTP_E_COM,
                          0u);
        }
#if (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON
        if (channel->Tx.Active && !channel->Dispatching &&
            (sender->Phase == CANTP_TX_SLOT)) {
            /* Defer direct callback submissions to Main to avoid inline
             * confirmation reentry. A promoted SDU already waits for
             * Main and must retain its flow-control priority check.
             * @see SWS_CanTp_00215, SWS_CanTp_00386 */
            channel->Sender.Phase = CANTP_TX_GAP;
        }
#endif /* (CANTP_PENDING_TX_NSDU_SUPPORT) == STD_ON */
    } else {
        const boolean first = !sender->Consecutive;
        const boolean boundary = first || (sender->BlockLeft == 1u);
        sender->Due = FALSE;
        sender->Consecutive = TRUE;
        /* The first CF has no predecessor. A confirmed CF starts the
         * next separation interval, including while waiting for FC. */
        sender->AgeUs = first ? CANTP_MAX_STMIN_US : 0u;
        sender->Sequence = (uint8)(((uint32)sender->Sequence + 1u) & 0x0Fu);
        if (sender->BlockLeft != 0u) {
            --sender->BlockLeft;
        }
        if (boundary) {
            sender->Phase = CANTP_TX_FLOW;
            channel->Tx.RemainingUs = sender->Sdu->NbsUs;
        } else {
            CanTp_GrantCf(channel);
        }
    }
}

/* ISO 15765-2:2024 9.6.5.5 requires the maximum delay for the rest
 * of this SDU once a reserved separation value has been received. */
static void CanTp_SetSeparation(CanTp_TransmissionType *sender, uint32 code)
{
    if (!sender->ReservedStmin) {
        const uint32 gapUs = CanTp_SeparationUs(code);
        sender->ReservedStmin = gapUs > CANTP_MAX_STMIN_US;
        sender->SeparationUs =
            sender->ReservedStmin ? CANTP_MAX_STMIN_US : gapUs;
    }
}

/* Compare the FC target against the data source. Fixed frame IDs are
 * already filtered by CanIf. Mixed addressing preserves N_AE.
 * @see SWS_CanTp_00334, SWS_CanTp_00336, SWS_CanTp_00283 */
static boolean CanTp_MatchesFlow(const CanTp_TransmissionType *sender,
                                 const PduInfoType *pdu, uint32 offset)
{
    const CanTp_ConnectionType *link = &sender->Sdu->Link;
    if (offset != 0u) {
        const uint32 target =
            (link->Format == CANTP_EXTENDED) ? link->NSa.Value : sender->Prefix;
        if (pdu->SduDataPtr[0] != target) {
            return FALSE;
        }
    }
    if (CanTp_Runtime.Config->RxFrames.Items[link->FcSlot - 1u].CanId32) {
        const Can_IdType pair = CanTp_ReversePair(sender->CanId);
        return (pdu->MetaDataPtr != NULL_PTR) &&
               ((CanTp_ReadItem(pdu->MetaDataPtr, 4u) & 0xFFFFu) == pair);
    }
    return TRUE;
}

/* Only an expected FC with matching N_AI can change N_Bs. WAIT ignores
 * the block and separation fields. WFTmax is a receiver-side limit.
 * @see SWS_CanTp_00057, SWS_CanTp_00309, SWS_CanTp_00315,
 * SWS_CanTp_00317, SWS_CanTp_00349, SWS_CanTp_00369 */
void CanTp_ReceiveFlow(PduIdType rxFrameId, const PduInfoType *pdu)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
        CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
        CanTp_TransmissionType *sender = &channel->Sender;
        /* A synchronous hook may deliver FC after this tick aged N_Bs
         * but before the main function reports its expiry. */
        if ((sender->Phase != CANTP_TX_FLOW) ||
            (channel->Tx.RemainingUs == 0u) ||
            (sender->Sdu->Link.FcSlot != ((uint32)rxFrameId + 1u))) {
            continue;
        }
        const CanTp_ConnectionType *link = &sender->Sdu->Link;
        const uint32 offset = CanTp_HasPrefix(link->Format) ? 1u : 0u;
        if ((pdu->SduLength <= offset) || (pdu->SduLength > 8u) ||
            ((pdu->SduDataPtr[offset] & 0xF0u) != 0x30u) ||
            !CanTp_MatchesFlow(sender, pdu, offset)) {
            continue;
        }
        const uint8 *pci = &pdu->SduDataPtr[offset];
        const boolean complete = pdu->SduLength >= (offset + 3u);
        if (link->Padding && (pdu->SduLength < 8u)) {
            CanTp_Abort(channel, CANTP_SID_RX, CANTP_E_PADDING,
                        complete ? pci[0] : 0u);
        } else if (!complete) {
            /* Incomplete FC, leave the original deadline running. */
        } else if (pci[0] == 0x30u) {
            sender->BlockLeft = pci[1];
            CanTp_SetSeparation(sender, pci[2]);
            sender->Due = FALSE;
            CanTp_GrantCf(channel);
            if (CanTp_FirstAttemptDue(sender)) {
                CanTp_TrySendFrame(channel, CANTP_SID_RX);
            }
        } else if (pci[0] == 0x31u) {
            sender->Due = FALSE;
            channel->Tx.RemainingUs = sender->Sdu->NbsUs;
        } else {
            CanTp_Abort(channel, CANTP_SID_RX, CANTP_E_COM, pci[0]);
        }
        return;
    }
}

void CanTp_ServiceTx(CanTp_ChannelType *channel)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    const CanTp_TxPhaseType phase = sender->Phase;
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* Preserve the Rx mailbox turn. Only a last-tick first attempt
     * needs another channel's replies to clear this handle now. */
    if ((channel->Tx.RemainingUs == 0u) && CanTp_FirstAttemptDue(sender)) {
        CanTp_DrainOverflow(sender->Sdu->Link.DataFrame);
        if (!sender->Due) {
            return; /* A synchronous hook retired or replaced this sender. */
        }
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    sender->Due = FALSE;
    if (CanTp_FirstAttemptDue(sender)) {
        CanTp_TrySendFrame(channel, CANTP_SID_MAIN);
        /* An inline callback can complete or replace the transfer.
         * Only a blocked first attempt can still owe N_Cs this tick. */
        if (channel->Tx.Active && (channel->Tx.RemainingUs == 0u) &&
            (CanTp_WaitsForSlot(sender->Phase) ||
             (sender->Phase == CANTP_TX_COPY))) {
            CanTp_Abort(channel, CANTP_SID_MAIN,
                        CANTP_E_CANTPNCS_TIMEOUT_OCCURRED, 0u);
        }
    } else if (channel->Tx.RemainingUs == 0u) {
        /* @see SWS_CanTp_00316, SWS_CanTp_00361, SWS_CanTp_00363,
         * SWS_CanTp_00365, SWS_CanTp_00229 */
        uint8 error;
        if ((phase == CANTP_TX_CONFIRM) || (phase == CANTP_TX_DRAINED)) {
            error = CANTP_E_CANTPNAS_TIMEOUT_OCCURRED;
        } else if (phase == CANTP_TX_FLOW) {
            error = CANTP_E_CANTPNBS_TIMEOUT_OCCURRED;
        } else {
            error = CANTP_E_CANTPNCS_TIMEOUT_OCCURRED;
        }
        CanTp_Abort(channel, CANTP_SID_MAIN, error, 0u);
    } else if ((phase == CANTP_TX_SLOT) || (phase == CANTP_TX_COPY)) {
        CanTp_TrySendFrame(channel, CANTP_SID_MAIN);
    } else {
        /* Waiting for STmin, a frame result or a matching FC. */
    }
}
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */

/* Keep the lower confirmation endpoint for physical Rx-only routes.
 * @see SWS_CanTp_00076 */
void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, CANTP_SID_CONFIRM, CANTP_E_UNINIT)) {
        return;
    }
    if (CanTp_Invalid(TxPduId >= cfg->TxFrames.Count, CANTP_SID_CONFIRM,
                      CANTP_E_INVALID_TX_ID)) {
        return;
    }
#if (LSDUR_TP_TX_ROUTE_COUNT) > 0
    /* A hook can release another channel sharing this handle. Hold it
     * through all notifications to prevent inline confirmation reentry.
     * @see SWS_CanTp_00215, SWS_CanTp_00248 */
    CanTp_FrameStateType *const slot = &CanTp_Runtime.Frames[TxPduId];
    if ((*slot == CANTP_FRAME_FREE) || (*slot == CANTP_FRAME_CONFIRMING)) {
        return;
    }
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* A refused FF has no live upper session. Report successful
     * transmission even after N_Ar expiry.
     * @see SWS_CanTp_00318, SWS_CanTp_00370 */
    if (*slot == CANTP_FRAME_OVFL) {
        const boolean pending = CanTp_Runtime.OverflowUs[TxPduId] != 0u;
        *slot = CANTP_FRAME_CONFIRMING;
        CanTp_Runtime.OverflowUs[TxPduId] = 0u;
        if (result == E_OK) {
            CanTp_Report(CANTP_SID_CONFIRM, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        } else if (pending) {
            CanTp_Report(CANTP_SID_CONFIRM, CANTP_E_COM);
        } else {
            /* The timeout already reported this failure. */
        }
        *slot = CANTP_FRAME_FREE;
        return;
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
    for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
        CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
        const CanTp_ReceptionType *receiver = &channel->Receiver;
        /* After N_Ar expires the old FC no longer owns a confirmation.
         * Fall through to release its slot or match a newer owner. The
         * main function still owes the original reception its failure.
         * @see SWS_CanTp_00311, SWS_CanTp_00248 */
        if ((receiver->Sdu != NULL_PTR) &&
            (receiver->Phase == CANTP_RX_CONFIRM) &&
            (channel->Rx.RemainingUs != 0u) &&
            (receiver->Sdu->Link.FcSlot == ((uint32)TxPduId + 1u))) {
            *slot = CANTP_FRAME_CONFIRMING;
            CanTp_ConfirmFlow(channel, result);
            *slot = CANTP_FRAME_FREE;
            return;
        }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
        if (channel->Tx.Active &&
            (channel->Sender.Sdu->Link.DataFrame == TxPduId)) {
            if (channel->Sender.Phase == CANTP_TX_CONFIRM) {
                *slot = CANTP_FRAME_CONFIRMING;
                CanTp_ConfirmData(channel, result);
                *slot = CANTP_FRAME_FREE;
                return;
            } else if (channel->Sender.Phase == CANTP_TX_COPY) {
                /* This owner has not submitted a frame yet. */
                return;
            } else {
                /* Another channel can own this slot between data frames. */
            }
        }
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
    }
    /* Also release a late confirmation with no live owner. */
    *slot = CANTP_FRAME_FREE;
#else
    (void)result;
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

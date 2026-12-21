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

/** @name Transmit services
 * @see SWS_CanTp_00212, SWS_CanTp_00246, SWS_CanTp_00213, SWS_CanTp_00215
 * @{ */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#define CANTP_SID_TX     0x49u
#define CANTP_SID_CANCEL 0x4Au
_Static_assert((LSDUR_TP_TX_ROUTE_COUNT) > 0, "Missing transport Tx frames");
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
/** @} */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

#if (PDUR_TP_TX_ROUTE_COUNT) > 0
static const CanTp_TxNSduType *CanTp_FindSender(PduIdType id, uint8 service)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, service, CANTP_E_UNINIT)) {
        return NULL_PTR;
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        if (cfg->Tx.Items[i].Link.Id == id) {
            return &cfg->Tx.Items[i];
        }
    }
    return NULL_PTR;
}

/* Only encoded address fields survive the request. Never retain caller
 * data or metadata. @see SWS_CanTp_00299, SWS_CanTp_00334 */
static boolean CanTp_Address(CanTp_ChannelType *channel,
                             const CanTp_ConnectionType *link,
                             const CanTp_FrameType *frame, const uint8 *items)
{
    uint32 prefix =
        (link->Format == CANTP_EXTENDED) ? link->Target : link->Extension;
    Can_IdType id = frame->CanId;
    if (link->Generic) {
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
    }
    if (prefix > 255u) {
        return FALSE;
    }
    channel->Sender.CanId = id;
    channel->Sender.Prefix = (uint8)prefix;
    return TRUE;
}

/* Keep a submitted slot reserved through late confirmation. A sender
 * waiting for FC, separation or a slot owns no lower resource.
 * @see SWS_CanTp_00075, SWS_CanTp_00229, SWS_CanTp_00248 */
static void CanTp_Finish(CanTp_ChannelType *channel, Std_ReturnType result,
                         uint8 service, uint8 error)
{
    const CanTp_TransmissionType idle = { 0 };
    const CanTp_ConnectionType *link = &channel->Sender.Sdu->Link;
    if (channel->Sender.Phase == CANTP_TX_COPY) {
        CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_FREE;
    }
    channel->Tx.Active = FALSE;
    channel->Tx.RemainingUs = 0u;
    channel->Sender = idle;
    if (error != 0u) {
        CanTp_Report(service, error);
        if ((error == CANTP_E_CANTPNAS_TIMEOUT_OCCURRED) ||
            (error == CANTP_E_CANTPNBS_TIMEOUT_OCCURRED) ||
            (error == CANTP_E_CANTPNCS_TIMEOUT_OCCURRED)) {
            CanTp_Report(service, CANTP_E_TX_COM);
        } else if ((error == CANTP_E_PADDING) ||
                   (error == CANTP_E_FC_OVERFLOW_RECEIVED)) {
            CanTp_Report(service, CANTP_E_COM);
        } else {
            /* The protocol error was already reported. */
        }
    }
    PduR_CanTpTxConfirmation(link->CallbackId, result);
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
        CanTp_Finish(channel, E_NOT_OK, service, CANTP_E_COM);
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
            CanTp_Finish(channel, E_NOT_OK, service, CANTP_E_COM);
        }
    }
}

Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    const CanTp_TxNSduType *sender = CanTp_FindSender(TxPduId, CANTP_SID_TX);
    if (CanTp_Invalid(sender == NULL_PTR, CANTP_SID_TX,
                      CANTP_E_INVALID_TX_ID)) {
        return E_NOT_OK;
    }
    if (CanTp_Invalid(PduInfoPtr == NULL_PTR, CANTP_SID_TX,
                      CANTP_E_PARAM_POINTER)) {
        return E_NOT_OK;
    }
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
    if ((length == 0u) || (length > link->Length) || channel->Tx.Active ||
        (CanTp_Runtime.Frames[link->DataFrame] != CANTP_FRAME_FREE)) {
        return E_NOT_OK;
    }
    if (!CanTp_Address(channel, link, frame, PduInfoPtr->MetaDataPtr)) {
        return E_NOT_OK;
    }
    /* Reserve before calling the upper layer. No pending Tx queue.
     * @see SWS_CanTp_00206, SWS_CanTp_00167, SWS_CanTp_00231 */
    CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_BUSY;
    channel->Sender.Sdu = sender;
    channel->Sender.Phase = CANTP_TX_COPY;
    channel->Sender.RemainingBytes = length;
    channel->Tx.Active = TRUE;
    channel->Tx.RemainingUs = sender->NcsUs;
    CanTp_SendFrame(channel, CANTP_SID_TX);
    return E_OK;
}

Std_ReturnType CanTp_CancelTransmit(PduIdType TxPduId)
{
    const CanTp_TxNSduType *sender =
        CanTp_FindSender(TxPduId, CANTP_SID_CANCEL);
    if (CanTp_Invalid(sender == NULL_PTR, CANTP_SID_CANCEL,
                      CANTP_E_INVALID_TX_ID)) {
        return E_NOT_OK;
    }
    CanTp_ChannelType *channel = &CanTp_Runtime.Channels[sender->Link.Channel];
    if (channel->Sender.Sdu != sender) {
        CanTp_Report(CANTP_SID_CANCEL, CANTP_E_OPER_NOT_SUPPORTED);
        return E_NOT_OK;
    }
    /* Preserve a timeout pending dispatch. GAP still owes its first CF
     * attempt. Main clears Due before that copy, which remains cancellable
     * even when a one-tick N_Cs has counted down to zero.
     * @see SWS_CanTp_00361, SWS_CanTp_00363, SWS_CanTp_00365 */
    if (!sender->Tc ||
        (channel->Sender.Due && (channel->Tx.RemainingUs == 0u) &&
         (channel->Sender.Phase != CANTP_TX_GAP))) {
        return E_NOT_OK;
    }
    CanTp_Finish(channel, E_NOT_OK, CANTP_SID_CANCEL, 0u);
    return E_OK;
}

/* CF credit starts N_Cs immediately for zero separation. Keep the
 * first attempt distinct from retries so even a one-tick budget permits
 * one fetch without recursive submission from an inline confirmation. */
static void CanTp_GrantCf(CanTp_ChannelType *channel)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    sender->Phase = CANTP_TX_GAP;
    channel->Tx.RemainingUs =
        (sender->SeparationUs == 0u) ? sender->Sdu->NcsUs : 0u;
}

/* A frame may also carry a receiver's FC. Acquire it before consuming
 * Com's frozen payload. Slot contention and BUSY share one copy budget.
 * @see SWS_CanTp_00167, SWS_CanTp_00248 */
static void CanTp_TrySendFrame(CanTp_ChannelType *channel, uint8 service)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    const uint32 index = sender->Sdu->Link.DataFrame;
    if (sender->Phase == CANTP_TX_GAP) {
        if (sender->AgeUs < sender->SeparationUs) {
            return;
        }
        if (sender->SeparationUs != 0u) {
            channel->Tx.RemainingUs = sender->Sdu->NcsUs;
        }
        sender->Phase = CANTP_TX_SLOT;
    }
    if (sender->Phase == CANTP_TX_SLOT) {
        if (CanTp_Runtime.Frames[index] != CANTP_FRAME_FREE) {
            return;
        }
        CanTp_Runtime.Frames[index] = CANTP_FRAME_BUSY;
        sender->Phase = CANTP_TX_COPY;
    }
    CanTp_SendFrame(channel, service);
}

/* Complete one lower frame. Never chain the next CF from confirmation,
 * even when the lower layer returns the result synchronously.
 * @see SWS_CanTp_00315, SWS_CanTp_00355, SWS_CanTp_00090 */
static void CanTp_ConfirmData(CanTp_ChannelType *channel, Std_ReturnType result)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    CanTp_Runtime.Frames[sender->Sdu->Link.DataFrame] = CANTP_FRAME_FREE;
    if (channel->Tx.RemainingUs == 0u) {
        /* The result releases the frame only. Leave the failure and
         * diagnostics to the due main tick, outside the calling hook. */
        sender->Phase = CANTP_TX_DRAINED;
    } else if (result != E_OK) {
        CanTp_Finish(channel, E_NOT_OK, CANTP_SID_CONFIRM, CANTP_E_COM);
    } else if (sender->RemainingBytes == 0u) {
        CanTp_Finish(channel, E_OK, CANTP_SID_CONFIRM, 0u);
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
            (link->Format == CANTP_EXTENDED) ? link->Source : sender->Prefix;
        if (pdu->SduDataPtr[0] != target) {
            return FALSE;
        }
    }
    if (link->Generic && ((link->Format == CANTP_NORMALFIXED) ||
                          (link->Format == CANTP_MIXED29BIT))) {
        const Can_IdType pair =
            ((sender->CanId & 0xFFu) << 8u) | ((sender->CanId >> 8u) & 0xFFu);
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
        if (link->Padding && (pdu->SduLength < 8u)) {
            CanTp_Finish(channel, E_NOT_OK, CANTP_SID_RX, CANTP_E_PADDING);
        } else if (pdu->SduLength < (offset + 3u)) {
            /* Incomplete FC, leave the original deadline running. */
        } else if (pci[0] == 0x30u) {
            sender->BlockLeft = pci[1];
            CanTp_SetSeparation(sender, pci[2]);
            sender->Due = FALSE;
            CanTp_GrantCf(channel);
            CanTp_TrySendFrame(channel, CANTP_SID_RX);
        } else if (pci[0] == 0x31u) {
            sender->Due = FALSE;
            channel->Tx.RemainingUs = sender->Sdu->NbsUs;
        } else {
            CanTp_Finish(channel, E_NOT_OK, CANTP_SID_RX,
                         (pci[0] == 0x32u) ? CANTP_E_FC_OVERFLOW_RECEIVED
                                           : CANTP_E_COM);
        }
        return;
    }
}

void CanTp_ServiceTx(CanTp_ChannelType *channel)
{
    CanTp_TransmissionType *sender = &channel->Sender;
    const CanTp_TxPhaseType phase = sender->Phase;
    sender->Due = FALSE;
    if (phase == CANTP_TX_GAP) {
        CanTp_TrySendFrame(channel, CANTP_SID_MAIN);
        /* An inline callback can complete or replace the transfer.
         * Only a blocked first attempt can still owe N_Cs this tick. */
        if (channel->Tx.Active && (channel->Tx.RemainingUs == 0u) &&
            ((sender->Phase == CANTP_TX_SLOT) ||
             (sender->Phase == CANTP_TX_COPY))) {
            CanTp_Finish(channel, E_NOT_OK, CANTP_SID_MAIN,
                         CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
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
        CanTp_Finish(channel, E_NOT_OK, CANTP_SID_MAIN, error);
    } else if ((phase == CANTP_TX_SLOT) || (phase == CANTP_TX_COPY)) {
        CanTp_TrySendFrame(channel, CANTP_SID_MAIN);
    } else {
        /* Waiting for a frame result or a matching FC. */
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
    if (CanTp_Runtime.Frames[TxPduId] == CANTP_FRAME_FREE) {
        return;
    }
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    /* A refused FF has no live upper session. Release its slot before
     * reporting success, including a confirmation after N_Ar expiry.
     * @see SWS_CanTp_00318, SWS_CanTp_00370 */
    if (CanTp_Runtime.Frames[TxPduId] == CANTP_FRAME_OVFL) {
        const boolean pending = CanTp_Runtime.OverflowUs[TxPduId] != 0u;
        CanTp_Runtime.Frames[TxPduId] = CANTP_FRAME_FREE;
        CanTp_Runtime.OverflowUs[TxPduId] = 0u;
        if (result == E_OK) {
            CanTp_Report(CANTP_SID_CONFIRM, CANTP_E_FC_OVERFLOW_TRANSMITTED);
        } else if (pending) {
            CanTp_Report(CANTP_SID_CONFIRM, CANTP_E_COM);
        } else {
            /* The timeout already reported this failure. */
        }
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
            CanTp_Runtime.Frames[TxPduId] = CANTP_FRAME_FREE;
            CanTp_ConfirmFlow(channel, result);
            return;
        }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
        if (channel->Tx.Active &&
            (channel->Sender.Sdu->Link.DataFrame == TxPduId)) {
            if (channel->Sender.Phase == CANTP_TX_CONFIRM) {
                CanTp_ConfirmData(channel, result);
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
    /* Late confirmation of an already terminated session. */
    CanTp_Runtime.Frames[TxPduId] = CANTP_FRAME_FREE;
#else
    (void)result;
#endif /* (LSDUR_TP_TX_ROUTE_COUNT) > 0 */
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

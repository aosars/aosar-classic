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
 * @brief Transmit single frames and dispatch data and FC confirmations.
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
    channel->CanId = id;
    channel->Prefix = (uint8)prefix;
    return TRUE;
}

/* A timeout or cancellation releases the channel but not a submitted
 * frame. Only its eventual confirmation can release that handle.
 * @see SWS_CanTp_00075, SWS_CanTp_00204, SWS_CanTp_00205 */
static void CanTp_Finish(CanTp_ChannelType *channel, Std_ReturnType result,
                         uint8 service, uint8 error)
{
    const CanTp_ConnectionType *link = &channel->Sender->Link;
    if (!channel->Submitted) {
        CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_FREE;
    }
    channel->Tx.Active = FALSE;
    channel->Tx.RemainingUs = 0u;
    channel->Sender = NULL_PTR;
    channel->Submitted = FALSE;
    /* Neither a synchronous diagnostic hook nor a completion callback
     * may finish this request twice or age its replacement. */
    channel->Due = FALSE;
    if (error != 0u) {
        CanTp_Report(service, error);
        if ((error == CANTP_E_CANTPNAS_TIMEOUT_OCCURRED) ||
            (error == CANTP_E_CANTPNCS_TIMEOUT_OCCURRED)) {
            CanTp_Report(service, CANTP_E_TX_COM);
        }
    }
    PduR_CanTpTxConfirmation(link->CallbackId, result);
}

/* Return the payload offset in the caller's 64-byte local frame.
 * @see SWS_CanTp_00231, SWS_CanTp_00354 */
static uint32 CanTp_EncodeHeader(const CanTp_ChannelType *channel, uint8 *bytes)
{
    const CanTp_ConnectionType *link = &channel->Sender->Link;
    const uint32 length = channel->PayloadBytes;
    uint32 start = CanTp_HasPrefix(link->Format) ? 1u : 0u;
    if (start != 0u) {
        bytes[0] = channel->Prefix;
    }
    if (length > (7u - start)) {
        bytes[start] = 0u;
        ++start;
    }
    bytes[start] = (uint8)length;
    ++start;
    return start;
}

/* One bounded stack frame. BUSY consumes no data and leaves N_Cs running.
 * @see SWS_CanTp_00086, SWS_CanTp_00272, SWS_CanTp_00184,
 * SWS_CanTp_00335, SWS_CanTp_00343, SWS_CanTp_00351 */
static void CanTp_SendSingle(CanTp_ChannelType *channel, uint8 service)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    const CanTp_TxNSduType *sender = channel->Sender;
    const CanTp_ConnectionType *link = &sender->Link;
    const CanTp_FrameType *frame = &cfg->TxFrames.Items[link->DataFrame];
    uint8 bytes[64];
    const uint32 length = channel->PayloadBytes;
    const uint32 start = CanTp_EncodeHeader(channel, bytes);
    const PduInfoType segment = { .SduDataPtr = &bytes[start],
                                  .SduLength = length };
    PduLengthType remaining = 0u;
    const BufReq_ReturnType copy =
        PduR_CanTpCopyTxData(link->CallbackId, &segment, NULL_PTR, &remaining);
    if ((channel->Sender != sender) || (copy == BUFREQ_E_BUSY)) {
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
        CanTp_WriteItem(item, 4u, channel->CanId);
        pdu.MetaDataPtr = item;
    }
    /* Passive CanIf may confirm inline and PduR may start another request.
     * A successful return must never touch the channel again. */
    channel->Submitted = TRUE;
    channel->Tx.RemainingUs = sender->NasUs;
    if (LSduR_CanTpTransmit(frame->LSduRId, &pdu) != E_OK) {
        /* A rejected write has no outstanding lower confirmation. */
        if (channel->Sender == sender) {
            channel->Submitted = FALSE;
            CanTp_Finish(channel, E_NOT_OK, service, CANTP_E_COM);
        } else {
            CanTp_Runtime.Frames[link->DataFrame] = CANTP_FRAME_FREE;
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
        }
        return E_NOT_OK;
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
    channel->Sender = sender;
    channel->PayloadBytes = length;
    channel->Tx.Active = TRUE;
    channel->Tx.RemainingUs = sender->NcsUs;
    CanTp_SendSingle(channel, CANTP_SID_TX);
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
    if (channel->Sender != sender) {
        CanTp_Report(CANTP_SID_CANCEL, CANTP_E_OPER_NOT_SUPPORTED);
        return E_NOT_OK;
    }
    if (!sender->Tc) {
        return E_NOT_OK;
    }
    CanTp_Finish(channel, E_NOT_OK, CANTP_SID_CANCEL, 0u);
    return E_OK;
}

void CanTp_ServiceTx(CanTp_ChannelType *channel)
{
    if (channel->Tx.RemainingUs == 0u) {
        /* Report both the deadline and the failed direction.
         * @see SWS_CanTp_00361, SWS_CanTp_00365, SWS_CanTp_00229 */
        CanTp_Finish(channel, E_NOT_OK, CANTP_SID_MAIN,
                     channel->Submitted ? CANTP_E_CANTPNAS_TIMEOUT_OCCURRED
                                        : CANTP_E_CANTPNCS_TIMEOUT_OCCURRED);
    } else if (!channel->Submitted) {
        CanTp_SendSingle(channel, CANTP_SID_MAIN);
    } else {
        /* N_As is still running. Only confirmation can complete the frame. */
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
        if ((receiver->Sdu != NULL_PTR) &&
            (receiver->Phase == CANTP_RX_CONFIRM) &&
            (receiver->Sdu->Link.FcSlot == ((uint32)TxPduId + 1u))) {
            CanTp_Runtime.Frames[TxPduId] = CANTP_FRAME_FREE;
            CanTp_ConfirmFlow(channel, result);
            return;
        }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
        if (channel->Tx.Active &&
            (channel->Sender->Link.DataFrame == TxPduId)) {
            if (channel->Submitted) {
                channel->Submitted = FALSE;
                if (result == E_OK) {
                    CanTp_Finish(channel, E_OK, CANTP_SID_CONFIRM, 0u);
                } else {
                    CanTp_Finish(channel, E_NOT_OK, CANTP_SID_CONFIRM,
                                 CANTP_E_COM);
                }
            }
            return;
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

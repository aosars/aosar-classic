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
 * @file CanTp_Single.c
 * @brief Transfer one CAN frame per accepted N-SDU on the serial task.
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
#include "Platform_Types.h"
#include "Std_Types.h"

/** @name Service identifiers
 * @see SWS_CanTp_00212, SWS_CanTp_00246, SWS_CanTp_00213,
 * SWS_CanTp_00214, SWS_CanTp_00215
 * @{ */
#define CANTP_SID_RX      0x42u
#define CANTP_SID_CONFIRM 0x40u
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
#define CANTP_SID_TX     0x49u
#define CANTP_SID_CANCEL 0x4Au
#define CANTP_SID_MAIN   0x06u
_Static_assert((LSDUR_TP_TX_ROUTE_COUNT) > 0, "Missing transport Tx frames");
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
#define CANTP_SID_CANCEL_RX 0x4Cu
_Static_assert((LSDUR_TP_RX_ROUTE_COUNT) > 0, "Missing transport Rx frames");
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
/** @} */

#define CANTP_START_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

static boolean CanTp_Invalid(boolean invalid, uint8 service, uint8 error)
{
#if (CANTP_DEV_ERROR_DETECT) == STD_ON
    if (invalid) {
        (void)Det_ReportError(CANTP_MODULE_ID, 0u, service, error);
    }
#else
    (void)service;
    (void)error;
#endif /* (CANTP_DEV_ERROR_DETECT) == STD_ON */
    return invalid;
}

static void CanTp_Report(uint8 service, uint8 error)
{
    (void)Det_ReportRuntimeError(CANTP_MODULE_ID, 0u, service, error);
}

/* ECU metadata items may be unaligned. Width is two or four bytes.
 * @see SWS_COMTYPE_00011 */
static uint32 CanTp_ReadItem(const uint8 *bytes, uint32 width)
{
    uint32 value = 0u;
    for (uint32 i = 0u; i < width; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        value |= (uint32)bytes[i] << (8u * i);
#else
        value = (value << 8u) | (uint32)bytes[i];
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
    return value;
}

static void CanTp_WriteItem(uint8 *bytes, uint32 width, uint32 value)
{
    for (uint32 i = 0u; i < width; ++i) {
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
        bytes[i] = (uint8)(value >> (8u * i));
#else
        bytes[(width - 1u) - i] = (uint8)(value >> (8u * i));
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    }
}

/* Called with at most 64 used bytes. FD padding is independent of
 * optional padding below eight bytes. @see SWS_CanTp_00351 */
static uint32 CanTp_WireBytes(uint32 used)
{
    if (used <= 8u) {
        return used;
    }
    if (used <= 24u) {
        return ((used + 3u) / 4u) * 4u;
    }
    return ((used + 15u) / 16u) * 16u;
}

#if (PDUR_TP_RX_ROUTE_COUNT) > 0
/* Match the configured address before interpreting PCI. Generic
 * connections deliver the address with StartOfReception only.
 * @see SWS_CanTp_00330, SWS_CanTp_00331 */
static boolean CanTp_Match(const CanTp_ConnectionType *link,
                           const PduInfoType *pdu, uint8 *items)
{
    const uint8 first = pdu->SduDataPtr[0];
    if (!link->Generic) {
        if (!CanTp_HasPrefix(link->Format)) {
            return TRUE;
        }
        return first == ((link->Format == CANTP_EXTENDED) ? link->Target
                                                          : link->Extension);
    }
    if (link->Format == CANTP_EXTENDED) {
        CanTp_WriteItem(items, 2u, first);
    } else if (link->Format == CANTP_MIXED) {
        items[0] = first;
    } else {
        if (pdu->MetaDataPtr == NULL_PTR) {
            return FALSE;
        }
        const Can_IdType id = CanTp_ReadItem(pdu->MetaDataPtr, 4u);
        CanTp_WriteItem(items, 2u, id & 0xFFu);
        CanTp_WriteItem(&items[2], 2u, (id >> 8u) & 0xFFu);
        if (link->Format == CANTP_MIXED29BIT) {
            items[4] = first;
        }
    }
    return TRUE;
}

/* A refused offer never acquired a buffer. Once accepted, even short
 * capacity must end in a single indication.
 * @see SWS_CanTp_00079, SWS_CanTp_00329, SWS_CanTp_00339,
 * SWS_CanTp_00081, SWS_CanTp_00353 */
static void CanTp_Deliver(const CanTp_ConnectionType *link, PduInfoType *data)
{
    CanTp_DirectionType *rx = &CanTp_Runtime.Channels[link->Channel].Rx;
    if (rx->Active) {
        return;
    }
    rx->Active = TRUE;
    CanTp_Runtime.Channels[link->Channel].Receiver = link;
    const PduIdType id = link->CallbackId;
    PduLengthType capacity = 0u;
    const BufReq_ReturnType offer =
        PduR_CanTpStartOfReception(id, data, data->SduLength, &capacity);
    if (offer == BUFREQ_OK) {
        Std_ReturnType result = E_NOT_OK;
        data->MetaDataPtr = NULL_PTR;
        /* Offer every valid SF, including one that exceeds upper storage.
         * Copy only after acceptance and within both bounds.
         * @see SWS_CanTp_00079, SWS_CanTp_00353, SWS_CanTp_00339 */
        if ((capacity >= data->SduLength) &&
            (data->SduLength <= link->Length)) {
            if (PduR_CanTpCopyRxData(id, data, &capacity) == BUFREQ_OK) {
                result = E_OK;
            }
        }
        if (result != E_OK) {
            CanTp_Report(CANTP_SID_RX, CANTP_E_COM);
        }
        PduR_CanTpRxIndication(id, result);
    }
    rx->Active = FALSE;
    CanTp_Runtime.Channels[link->Channel].Receiver = NULL_PTR;
}

Std_ReturnType CanTp_CancelReceive(PduIdType RxPduId)
{
    const CanTp_ConfigType *cfg = CanTp_Runtime.Config;
    if (CanTp_Invalid(cfg == NULL_PTR, CANTP_SID_CANCEL_RX, CANTP_E_UNINIT)) {
        return E_NOT_OK;
    }
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if (link->Id == RxPduId) {
            /* Single-frame delivery is indivisible, even in a callback.
             * @see SWS_CanTp_00260, SWS_CanTp_00262 */
            if (CanTp_Runtime.Channels[link->Channel].Receiver != link) {
                CanTp_Report(CANTP_SID_CANCEL_RX, CANTP_E_OPER_NOT_SUPPORTED);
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

/* CAN_DL selects the PCI encoding. The escaped SF_DL must need this
 * DLC, including the address byte but excluding any trailing filler.
 * @see SWS_CanTp_00350, SWS_CanTp_00116, SWS_CanTp_00345 */
static void CanTp_ReceiveSingle(const CanTp_ConnectionType *link,
                                const PduInfoType *pdu, uint8 *items)
{
    const uint32 size = pdu->SduLength;
    const uint32 offset = CanTp_HasPrefix(link->Format) ? 1u : 0u;
    if (size <= offset) {
        return;
    }
    const uint8 pci = pdu->SduDataPtr[offset];
    if (pci >= 0x10u) {
        /* Functional addressing never opens a segmented session.
         * @see SWS_CanTp_00093 */
        if (link->Functional && (pci < 0x20u) && (size >= 8u)) {
            const uint32 declared =
                (((uint32)pci & 0x0Fu) << 8u) | pdu->SduDataPtr[offset + 1u];
            /* The escape form must exceed the 12-bit length range. */
            const uint8 *header = &pdu->SduDataPtr[offset];
            const boolean longForm =
                (declared == 0u) && ((header[2] != 0u) || (header[3] != 0u) ||
                                     (header[4] >= 0x10u));
            if (longForm || (declared > CanTp_SfLimit(size, offset != 0u))) {
                CanTp_Report(CANTP_SID_RX, CANTP_E_INVALID_TATYPE);
            }
        }
        return;
    }
    if (link->Padding && (size < 8u)) {
        CanTp_Report(CANTP_SID_RX, CANTP_E_PADDING);
        return;
    }
    uint32 start = offset + 1u;
    uint32 length = pci;
    if (size > 8u) {
        length = pdu->SduDataPtr[start];
        ++start;
        if ((pci != 0u) || (length <= (7u - offset)) ||
            (length > (size - start)) ||
            (CanTp_WireBytes(start + length) != size)) {
            return;
        }
    }
    if ((size <= 8u) && !link->Padding && (length != (size - start))) {
        return;
    }
    if ((length == 0u) || (length > (size - start))) {
        return;
    }
    PduInfoType data = { .SduDataPtr = &pdu->SduDataPtr[start],
                         .SduLength = length,
                         .MetaDataPtr = link->Generic ? items : NULL_PTR };
    CanTp_Deliver(link, &data);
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
#if (PDUR_TP_RX_ROUTE_COUNT) > 0
    const uint32 size = PduInfoPtr->SduLength;
    if ((size == 0u) || (size > frame->Length) || (size > 64u) ||
        (size != CanTp_WireBytes(size))) {
        return;
    }
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        uint8 items[5];
        if (link->DataFrame != RxPduId) {
            continue;
        }
        if (CanTp_Match(link, PduInfoPtr, items)) {
            CanTp_ReceiveSingle(link, PduInfoPtr, items);
            break;
        }
    }
#endif /* (PDUR_TP_RX_ROUTE_COUNT) > 0 */
}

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
        CanTp_Runtime.Reserved[link->DataFrame] = FALSE;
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
            CanTp_Runtime.Reserved[link->DataFrame] = FALSE;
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
        CanTp_Runtime.Reserved[link->DataFrame]) {
        return E_NOT_OK;
    }
    if (!CanTp_Address(channel, link, frame, PduInfoPtr->MetaDataPtr)) {
        return E_NOT_OK;
    }
    /* Reserve before calling the upper layer. No pending Tx queue.
     * @see SWS_CanTp_00206, SWS_CanTp_00167, SWS_CanTp_00231 */
    CanTp_Runtime.Reserved[link->DataFrame] = TRUE;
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
#if (PDUR_TP_TX_ROUTE_COUNT) > 0
    if (!CanTp_Runtime.Reserved[TxPduId]) {
        return;
    }
    for (uint32 i = 0u; i < cfg->ChannelCount; ++i) {
        CanTp_ChannelType *channel = &CanTp_Runtime.Channels[i];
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
    }
    /* Late confirmation of an already terminated session. */
    CanTp_Runtime.Reserved[TxPduId] = FALSE;
#else
    /* A reverse-only frame has no submitted SF to complete. */
    (void)result;
#endif /* (PDUR_TP_TX_ROUTE_COUNT) > 0 */
}

#define CANTP_STOP_SEC_CODE
#include "CanTp_MemMap.h" /* IWYU pragma: keep */

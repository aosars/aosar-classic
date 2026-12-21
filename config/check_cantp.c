/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_cantp.c
 * @brief Validate the offline CAN transport tables before host integration.
 */
#include "check_cantp.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "CanIf_Config.h"
#include "Can_GeneralTypes.h"
#include "Std_Types.h"

/* A derived switch must have the same value in the preprocessor and C. */
#if (CANTP_CHANGE_PARAMETER_API) == STD_ON
_Static_assert((CANTP_CHANGE_PARAMETER_API) == STD_ON,
               "Invalid CANTP_CHANGE_PARAMETER_API");
#else
_Static_assert((CANTP_CHANGE_PARAMETER_API) == STD_OFF,
               "Invalid CANTP_CHANGE_PARAMETER_API");
#endif /* (CANTP_CHANGE_PARAMETER_API) == STD_ON */

#if (CANTP_READ_PARAMETER_API) == STD_ON
_Static_assert((CANTP_READ_PARAMETER_API) == STD_ON,
               "Invalid CANTP_READ_PARAMETER_API");
#else
_Static_assert((CANTP_READ_PARAMETER_API) == STD_OFF,
               "Invalid CANTP_READ_PARAMETER_API");
#endif /* (CANTP_READ_PARAMETER_API) == STD_ON */

/* The frame index is the callback handle. Multiple connections may use
 * that handle, but two rows must not name the same LSduR endpoint. */
static boolean valid_frames(const CanTp_FrameType *frames, uint32 count,
                            boolean allowFd)
{
    if ((count > 65536u) || ((count == 0u) != (frames == NULL_PTR))) {
        return FALSE;
    }
    for (uint32 i = 0u; i < count; ++i) {
        const CanTp_FrameType *frame = &frames[i];
        const Can_IdType id = frame->CanId;
        const boolean fd = (id & AOSAR_CAN_FD_FLAG) != 0u;
        if (!valid_tp_capacity(frame->Length) ||
            (frame->Length > CanIf_FrameLengthLimit(id)) || (fd && !allowFd)) {
            return FALSE;
        }
        for (uint32 j = 0u; j < i; ++j) {
            if (frames[j].LSduRId == frame->LSduRId) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/* Include up to one scheduling delay per timer. Widen before rounding,
 * addition and multiplication. The bound is strict, even at equality. */
static boolean within_budget(const CanTp_ConfigType *cfg, uint32 firstUs,
                             uint32 secondUs, uint32 peerUs)
{
    const uint64 tick = cfg->PeriodUs;
    const uint64 first = ((uint64)firstUs + tick - 1u) / tick;
    const uint64 second = ((uint64)secondUs + tick - 1u) / tick;
    const uint64 worst =
        ((first + second) * tick) + (2u * (uint64)cfg->JitterUs);
    return (worst * 10u) < ((uint64)peerUs * 9u);
}

static boolean has_prefix(CanTp_FormatType format)
{
    return (format == CANTP_EXTENDED) || (format == CANTP_MIXED) ||
           (format == CANTP_MIXED29BIT);
}

/* The host fixes SDU item order as source, target, extension where used.
 * Dynamic CAN IDs are confined to Normal Fixed and Mixed 29. */
static boolean valid_address(const CanTp_ConnectionType *link,
                             const CanTp_FrameType *frame, boolean reverse)
{
    const boolean extended = (frame->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u;
    const boolean pair = (link->Format == CANTP_NORMALFIXED) ||
                         (link->Format == CANTP_MIXED29BIT);
    if ((frame->CanId32 != (link->Generic && pair)) ||
        ((link->Format == CANTP_MIXED) && extended) || (pair && !extended)) {
        return FALSE;
    }
    if (pair && !link->Generic) {
        const uint32 source = reverse ? link->Target : link->Source;
        const uint32 target = reverse ? link->Source : link->Target;
        return ((frame->CanId & 0xFFu) == source) &&
               (((frame->CanId >> 8u) & 0xFFu) == target);
    }
    return TRUE;
}

/* Local IDs can have holes. A nonzero projected length marks ownership. */
static boolean bind_sdu(const CanTp_ConfigType *cfg,
                        const CanTp_ConnectionType *link, boolean receive,
                        Aosar_TpBindingType *map, uint32 size)
{
    if ((link->Id >= size) || (map[link->Id].Length != 0u) ||
        (link->Length == 0u) || (link->Channel >= cfg->ChannelCount) ||
        (link->Generic && !cfg->GenericConnections) || (link->Source > 255u) ||
        (link->Target > 255u) || (link->Extension > 255u)) {
        return FALSE;
    }
    uint8 width;
    switch (link->Format) {
    case CANTP_STANDARD:
        if (link->Generic) {
            return FALSE;
        }
        width = 0u;
        break;
    case CANTP_EXTENDED:
        width = 2u;
        break;
    case CANTP_MIXED:
        width = 1u;
        break;
    case CANTP_NORMALFIXED:
        width = 4u;
        break;
    case CANTP_MIXED29BIT:
        width = 5u;
        break;
    default:
        return FALSE;
    }
    const uint32 dataCount =
        receive ? cfg->RxFrames.Count : cfg->TxFrames.Count;
    const uint32 fcCount = receive ? cfg->TxFrames.Count : cfg->RxFrames.Count;
    if ((link->DataFrame >= dataCount) || (link->FcSlot > fcCount)) {
        return FALSE;
    }
    const CanTp_FrameType *data = receive
                                      ? &cfg->RxFrames.Items[link->DataFrame]
                                      : &cfg->TxFrames.Items[link->DataFrame];
    if (!valid_address(link, data, FALSE)) {
        return FALSE;
    }
    Aosar_TpFcType flow = AOSAR_TP_NO_FC;
    if (link->FcSlot != 0u) {
        const uint32 index = link->FcSlot - 1u;
        const CanTp_FrameType *fc =
            receive ? &cfg->TxFrames.Items[index] : &cfg->RxFrames.Items[index];
        if (link->Functional || !valid_address(link, fc, TRUE) ||
            ((data->CanId & AOSAR_CAN_FD_FLAG) !=
             (fc->CanId & AOSAR_CAN_FD_FLAG))) {
            return FALSE;
        }
        flow = receive ? AOSAR_TP_TX_FC : AOSAR_TP_RX_FC;
    } else {
        /* A physical sender can select an eight-byte FF even on FD.
         * Functional addressing permits SF only.
         * @see SWS_CanTp_00350 */
        const uint32 bytes = (receive && !link->Functional) ? 8u : data->Length;
        if (link->Length > tp_sf_limit(bytes, has_prefix(link->Format))) {
            return FALSE;
        }
    }
    Aosar_TpBindingType *peer = &map[link->Id];
    peer->CallbackId = link->CallbackId;
    peer->Length = link->Length;
    peer->AddressBytes = link->Generic ? width : 0u;
    peer->FrameBytes = data->Length;
    peer->FlowControl = flow;
    return TRUE;
}

/* Only the data target is dynamic on a generic Extended connection.
 * Incoming FC still selects the fixed data source.
 * @see SWS_CanTp_00334, SWS_CanTp_00094 */
static uint32 prefix_key(const CanTp_ConnectionType *link, boolean fc)
{
    if (fc && (link->Format == CANTP_EXTENDED)) {
        return link->Source;
    }
    if (link->Generic) {
        return 256u; /* Wildcard beyond the validated one-byte range. */
    }
    return (link->Format == CANTP_EXTENDED) ? link->Target : link->Extension;
}

/* Check only incoming keys. Tx frames can be shared until confirmation.
 * Data and FC have different PCI types but must agree on the PCI offset.
 * @see SWS_CanTp_00094, SWS_CanTp_00248 */
static boolean distinct_inputs(const CanTp_ConfigType *cfg,
                               const CanTp_ConnectionType *a, boolean aFc,
                               const CanTp_ConnectionType *b, boolean bFc)
{
    const uint32 left = aFc ? (a->FcSlot - 1u) : a->DataFrame;
    const uint32 right = bFc ? (b->FcSlot - 1u) : b->DataFrame;
    if (left != right) {
        return TRUE;
    }
    const boolean prefix = has_prefix(a->Format);
    if ((prefix != has_prefix(b->Format)) ||
        (!prefix && !cfg->RxFrames.Items[left].CanId32 &&
         (a->Channel != b->Channel))) {
        return FALSE;
    }
    if (aFc != bFc) {
        return TRUE;
    }
    const uint32 keyA = prefix_key(a, aFc);
    const uint32 keyB = prefix_key(b, bFc);
    return prefix && (keyA < 256u) && (keyB < 256u) && (keyA != keyB);
}

/* A block with two CFs starts N_Cr before the mandatory separation.
 * No such gap exists with BS=1 or when FF plus one CF suffices.
 * Check the shortest possible RX_DL (8 bytes) even for FD.
 * @see SWS_CanTp_00312, SWS_CanTp_00350, ECUC_CanTp_00252 */
static boolean valid_gap(const CanTp_RxNSduType *rx)
{
    const uint32 encoded = rx->STmin;
    uint32 gapUs;
    if (encoded <= 0x7Fu) {
        gapUs = encoded * 1000u;
    } else if ((encoded >= 0xF1u) && (encoded <= 0xF9u)) {
        gapUs = (encoded - 0xF0u) * 100u;
    } else {
        return FALSE;
    }
    const uint32 payload = has_prefix(rx->Link.Format) ? 7u : 8u;
    return (rx->Bs == 1u) || (rx->Link.Length <= ((2u * payload) - 3u)) ||
           (gapUs < rx->NcrUs);
}

/* The count is derived from the bindings. Reject gaps in the channel
 * numbering without allocating another channel table.
 * @see SWS_CanTp_00121, SWS_CanTp_00289 */
static boolean channels_used(const CanTp_ConfigType *cfg)
{
    for (uint32 channel = 0u; channel < cfg->ChannelCount; ++channel) {
        boolean used = FALSE;
        for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
            if (cfg->Rx.Items[i].Link.Channel == channel) {
                used = TRUE;
                break;
            }
        }
        for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
            if (cfg->Tx.Items[i].Link.Channel == channel) {
                used = TRUE;
                break;
            }
        }
        if (!used) {
            return FALSE;
        }
    }
    return TRUE;
}

boolean Aosar_CheckCanTp(const CanTp_ConfigType *cfg, Aosar_TpBindingType *rx,
                         uint32 rxSize, Aosar_TpBindingType *tx, uint32 txSize)
{
    if ((cfg == NULL_PTR) || (cfg->PeriodUs == 0u) ||
        (cfg->ChannelCount == 0u) || (cfg->GenericConnections && !cfg->DynId) ||
        ((cfg->Rx.Count == 0u) && (cfg->Tx.Count == 0u)) || (rxSize > 65536u) ||
        (txSize > 65536u) || (cfg->Rx.Count > rxSize) ||
        (cfg->Tx.Count > txSize) ||
        ((cfg->Rx.Count == 0u) != (cfg->Rx.Items == NULL_PTR)) ||
        ((rxSize != 0u) && (rx == NULL_PTR)) ||
        ((cfg->Tx.Count == 0u) != (cfg->Tx.Items == NULL_PTR)) ||
        ((txSize != 0u) && (tx == NULL_PTR)) ||
        !valid_frames(cfg->RxFrames.Items, cfg->RxFrames.Count,
                      cfg->FlexibleDataRate) ||
        !valid_frames(cfg->TxFrames.Items, cfg->TxFrames.Count,
                      cfg->FlexibleDataRate)) {
        return FALSE;
    }
    const Aosar_TpBindingType spare = { 0 };
    for (uint32 i = 0u; i < rxSize; ++i) {
        rx[i] = spare;
    }
    for (uint32 i = 0u; i < txSize; ++i) {
        tx[i] = spare;
    }
    for (uint32 i = 0u; i < cfg->Rx.Count; ++i) {
        const CanTp_RxNSduType *sdu = &cfg->Rx.Items[i];
        const CanTp_ConnectionType *link = &sdu->Link;
        if (!bind_sdu(cfg, link, TRUE, rx, rxSize)) {
            return FALSE;
        }
        /* CanTpNbr includes N_Ar. Subtract only after checking the budget.
         * @see ECUC_CanTp_00245, ECUC_CanTp_00252 */
        if (link->FcSlot != 0u) {
            if ((sdu->NarUs == 0u) || (sdu->NbrUs <= sdu->NarUs) ||
                (sdu->NcrUs == 0u) || !valid_gap(sdu) ||
                !within_budget(cfg, sdu->NbrUs - sdu->NarUs, sdu->NarUs,
                               sdu->PeerNbsUs)) {
                return FALSE;
            }
        }
        for (uint32 j = 0u; j < i; ++j) {
            if (!distinct_inputs(cfg, link, FALSE, &cfg->Rx.Items[j].Link,
                                 FALSE)) {
                return FALSE;
            }
        }
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_TxNSduType *sdu = &cfg->Tx.Items[i];
        const CanTp_ConnectionType *link = &sdu->Link;
        /* Even a single frame waits for CopyTxData before submission.
         * @see SWS_CanTp_00167, SWS_CanTp_00086 */
        if ((sdu->NasUs == 0u) || (sdu->NcsUs == 0u)) {
            return FALSE;
        }
        if (!bind_sdu(cfg, link, FALSE, tx, txSize)) {
            return FALSE;
        }
        if (link->FcSlot == 0u) {
            continue;
        }
        if ((sdu->NbsUs == 0u) ||
            !within_budget(cfg, sdu->NcsUs, sdu->NasUs, sdu->PeerNcrUs)) {
            return FALSE;
        }
        for (uint32 j = 0u; j < i; ++j) {
            const CanTp_ConnectionType *other = &cfg->Tx.Items[j].Link;
            if ((other->FcSlot != 0u) &&
                !distinct_inputs(cfg, link, TRUE, other, TRUE)) {
                return FALSE;
            }
        }
        for (uint32 j = 0u; j < cfg->Rx.Count; ++j) {
            if (!distinct_inputs(cfg, link, TRUE, &cfg->Rx.Items[j].Link,
                                 FALSE)) {
                return FALSE;
            }
        }
    }
    return channels_used(cfg);
}

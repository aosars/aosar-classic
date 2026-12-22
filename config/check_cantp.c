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
                            const CanTp_ConfigType *cfg)
{
    for (uint32 i = 0u; i < count; ++i) {
        const CanTp_FrameType *frame = &frames[i];
        const Can_IdType id = frame->CanId;
        const boolean fd = (id & AOSAR_CAN_FD_FLAG) != 0u;
        if (!valid_tp_capacity(frame->Length) ||
            (frame->Length > CanIf_FrameLengthLimit(id)) ||
            (fd && !cfg->FlexibleDataRate) ||
            (frame->CanId32 &&
             (!cfg->DynId || ((id & AOSAR_CAN_EXTENDED_FLAG) == 0u)))) {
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

/* Keep missing containers distinct from explicit zero, including when
 * a generic transfer will supply its own address.
 * @see ECUC_CanTp_00254, ECUC_CanTp_00255, ECUC_CanTp_00285 */
static boolean valid_octet(const CanTp_AddressType *address)
{
    return address->Present ? (address->Value <= 255u) : (address->Value == 0u);
}

/* With DynId, a generic peer can omit the remote container only.
 * Specific dynamic routes must resolve both octets without SDU metadata.
 * @see ECUC_CanTp_00139, ECUC_CanTp_00253, ECUC_CanTp_00284 */
static boolean valid_containers(const CanTp_ConnectionType *link,
                                boolean receive, boolean dynId)
{
    if (!valid_octet(&link->NSa) || !valid_octet(&link->NTa) ||
        !valid_octet(&link->NAe)) {
        return FALSE;
    }
    if (link->Format == CANTP_EXTENDED) {
        return link->NTa.Present && (link->Functional || link->NSa.Present);
    }
    if (((link->Format == CANTP_MIXED) || (link->Format == CANTP_MIXED29BIT)) &&
        !link->NAe.Present) {
        return FALSE;
    }
    if (dynId && ((link->Format == CANTP_NORMALFIXED) ||
                  (link->Format == CANTP_MIXED29BIT))) {
        return (link->NSa.Present || (link->Generic && receive)) &&
               (link->NTa.Present || (link->Generic && !receive));
    }
    return TRUE;
}

/* PF is a host profile constraint, independent of priority and FDF.
 * For a static ID the data frame supplies any omitted octets. When
 * checking FC, data points to that frame even if the tables alias.
 * @see ECUC_CanTp_00302, ECUC_CanTp_00303, SWS_CanTp_00335 */
static boolean valid_address(const CanTp_ConnectionType *link,
                             const CanTp_FrameType *frame,
                             const CanTp_FrameType *data)
{
    const boolean extended = (frame->CanId & AOSAR_CAN_EXTENDED_FLAG) != 0u;
    const boolean mixed = link->Format == CANTP_MIXED29BIT;
    if (!mixed && (link->Format != CANTP_NORMALFIXED)) {
        return !frame->CanId32 && ((link->Format != CANTP_MIXED) || !extended);
    }
    const uint32 pf = (frame->CanId >> 16u) & 0xFFu;
    const uint32 expected = mixed ? (link->Functional ? 0xCDu : 0xCEu)
                                  : (link->Functional ? 0xDBu : 0xDAu);
    if (!extended || (pf != expected) || (link->Generic && !frame->CanId32)) {
        return FALSE;
    }
    if (frame->CanId32) {
        return TRUE;
    }
    const uint32 source = frame->CanId & 0xFFu;
    const uint32 target = (frame->CanId >> 8u) & 0xFFu;
    if (data != NULL_PTR) {
        return (source == ((data->CanId >> 8u) & 0xFFu)) &&
               (target == (data->CanId & 0xFFu));
    }
    return (!link->NSa.Present || (link->NSa.Value == source)) &&
           (!link->NTa.Present || (link->NTa.Value == target));
}

/* Local IDs can have holes. A nonzero projected length marks ownership. */
static boolean bind_sdu(const CanTp_ConfigType *cfg,
                        const CanTp_ConnectionType *link, boolean receive,
                        Aosar_TpBindingType *map, uint32 size)
{
    if ((link->Id >= size) || (map[link->Id].Length != 0u) ||
        (link->Generic && !cfg->GenericConnections) ||
        !valid_containers(link, receive, cfg->DynId)) {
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
    const CanTp_FrameType *data = receive
                                      ? &cfg->RxFrames.Items[link->DataFrame]
                                      : &cfg->TxFrames.Items[link->DataFrame];
    if (!valid_address(link, data, NULL_PTR)) {
        return FALSE;
    }
    Aosar_TpFcType flow = AOSAR_TP_NO_FC;
    if (link->FcSlot != 0u) {
        const uint32 index = link->FcSlot - 1u;
        const CanTp_FrameType *fc =
            receive ? &cfg->TxFrames.Items[index] : &cfg->RxFrames.Items[index];
        if (link->Functional || (data->CanId32 != fc->CanId32) ||
            !valid_address(link, fc, data) ||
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
        if (link->Length >
            CanTp_SfLimit(bytes, CanTp_HasPrefix(link->Format))) {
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
        return link->NSa.Value;
    }
    if (link->Generic) {
        return 256u; /* Wildcard beyond the validated one-byte range. */
    }
    return (link->Format == CANTP_EXTENDED) ? link->NTa.Value : link->NAe.Value;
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
    const boolean prefix = CanTp_HasPrefix(a->Format);
    if ((prefix != CanTp_HasPrefix(b->Format)) ||
        (!prefix && !cfg->RxFrames.Items[left].CanId32 &&
         (a->Channel != b->Channel))) {
        return FALSE;
    }
    if (aFc != bFc) {
        return TRUE;
    }
    /* Specific data and Normal Fixed FC keys include the CAN ID pair.
     * Mixed FC must remain unique by handle and N_AE alone. Generic
     * pairs cover all peers, so they cannot disambiguate two rows. */
    if (cfg->RxFrames.Items[left].CanId32 && (!aFc || !prefix) && !a->Generic &&
        !b->Generic &&
        ((a->NSa.Value != b->NSa.Value) || (a->NTa.Value != b->NTa.Value))) {
        return TRUE;
    }
    const uint32 keyA = prefix_key(a, aFc);
    const uint32 keyB = prefix_key(b, bFc);
    return prefix && (keyA < 256u) && (keyB < 256u) && (keyA != keyB);
}

boolean Aosar_CheckCanTp(const CanTp_ConfigType *cfg, Aosar_TpBindingType *rx,
                         uint32 rxSize, Aosar_TpBindingType *tx, uint32 txSize)
{
    if ((rxSize > 65536u) || (txSize > 65536u) ||
        ((rxSize != 0u) && (rx == NULL_PTR)) ||
        ((txSize != 0u) && (tx == NULL_PTR)) || (cfg == NULL_PTR) ||
        (cfg->Rx.Count > rxSize) || (cfg->Tx.Count > txSize) ||
        !CanTp_ValidateChannels(cfg) ||
        !valid_frames(cfg->RxFrames.Items, cfg->RxFrames.Count, cfg) ||
        !valid_frames(cfg->TxFrames.Items, cfg->TxFrames.Count, cfg)) {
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
        if (!bind_sdu(cfg, link, TRUE, rx, rxSize) ||
            !CanTp_ValidSTmin(sdu, sdu->STmin)) {
            return FALSE;
        }
        /* CanTpNbr includes N_Ar. Subtract only after checking the budget.
         * @see ECUC_CanTp_00245, ECUC_CanTp_00252 */
        if (link->FcSlot != 0u) {
            if ((sdu->NarUs == 0u) || (sdu->NbrUs <= sdu->NarUs) ||
                (sdu->NcrUs == 0u) ||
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
    return TRUE;
}

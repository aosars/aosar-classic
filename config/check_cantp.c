/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file check_cantp.c
 * @brief Validate the offline CAN transport tables before host integration.
 */
#include "check_cantp.h"
#include "CanTp.h"
#include "CanTp_Config.h"
#include "Std_Types.h"

/* The frame index is the callback handle. Multiple connections may use
 * that handle, but two rows must not name the same LSduR endpoint. */
static boolean valid_endpoints(const CanTp_FrameType *frames, uint32 count)
{
    for (uint32 i = 0u; i < count; ++i) {
        for (uint32 j = 0u; j < i; ++j) {
            if (frames[j].LSduRId == frames[i].LSduRId) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/* PF is a host profile constraint, independent of priority and FDF.
 * @see ECUC_CanTp_00250, ECUC_CanTp_00270 */
static boolean valid_pf(const CanTp_ConnectionType *link,
                        const CanTp_FrameType *frame)
{
    const boolean mixed = link->Format == CANTP_MIXED29BIT;
    if (!mixed && (link->Format != CANTP_NORMALFIXED)) {
        return TRUE;
    }
    const uint32 pf = (frame->CanId >> 16u) & 0xFFu;
    const uint32 expected = mixed ? (link->Functional ? 0xCDu : 0xCEu)
                                  : (link->Functional ? 0xDBu : 0xDAu);
    return pf == expected;
}

/* Local IDs can have holes. A nonzero projected length marks ownership. */
static boolean bind_sdu(const CanTp_ConfigType *cfg,
                        const CanTp_ConnectionType *link, boolean receive,
                        Aosar_TpBindingType *map, uint32 size)
{
    if ((link->Id >= size) || (map[link->Id].Length != 0u)) {
        return FALSE;
    }
    uint8 width;
    switch (link->Format) {
    case CANTP_STANDARD:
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
    if (!valid_pf(link, data)) {
        return FALSE;
    }
    Aosar_TpFcType flow = AOSAR_TP_NO_FC;
    if (link->FcSlot != 0u) {
        const uint32 index = link->FcSlot - 1u;
        const CanTp_FrameType *fc =
            receive ? &cfg->TxFrames.Items[index] : &cfg->RxFrames.Items[index];
        if (!valid_pf(link, fc)) {
            return FALSE;
        }
        flow = receive ? AOSAR_TP_TX_FC : AOSAR_TP_RX_FC;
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
 * In either direction the FC target is the fixed data source.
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

/* At different PCI offsets the address must not look like the other
 * role's PCI. Reserve all SF/FF/CF and FC codes, including invalid FS.
 * A wildcard can match any of them.
 * @see SWS_CanTp_00328, SWS_CanTp_00094, SWS_CanTp_00283, SWS_CanTp_00284 */
static boolean distinct_pci(const CanTp_ConnectionType *a, boolean aFc,
                            const CanTp_ConnectionType *b, boolean bFc)
{
    const boolean prefix = CanTp_HasPrefix(a->Format);
    if (prefix != CanTp_HasPrefix(b->Format)) {
        const uint32 key = prefix ? prefix_key(a, aFc) : prefix_key(b, bFc);
        const boolean plainFc = prefix ? bFc : aFc;
        return (key < 256u) &&
               (plainFc ? ((key & 0xF0u) != 0x30u) : (key >= 0x30u));
    }
    if (aFc != bFc) {
        return TRUE;
    }
    if (!prefix) {
        return FALSE;
    }
    const uint32 keyA = prefix_key(a, aFc);
    const uint32 keyB = prefix_key(b, bFc);
    return (keyA < 256u) && (keyB < 256u) && (keyA != keyB);
}

/* Only addressing or metadata permits sharing an input across channels.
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
    const boolean prefixed =
        CanTp_HasPrefix(a->Format) || CanTp_HasPrefix(b->Format);
    if (!prefixed && !cfg->RxFrames.Items[left].CanId32 &&
        (a->Channel != b->Channel)) {
        return FALSE;
    }
    /* Specific data and Normal Fixed FC keys include the CAN ID pair.
     * Mixed FC must remain unique by handle and N_AE alone. Generic
     * pairs cover all peers, so they cannot disambiguate two rows. */
    if ((aFc == bFc) && cfg->RxFrames.Items[left].CanId32 &&
        (!aFc || !prefixed) && !a->Generic && !b->Generic &&
        (CanTp_ConfiguredPair(a) != CanTp_ConfiguredPair(b))) {
        return TRUE;
    }
    return distinct_pci(a, aFc, b, bFc);
}

boolean Aosar_CheckCanTp(const CanTp_ConfigType *cfg, Aosar_TpBindingType *rx,
                         uint32 rxSize, Aosar_TpBindingType *tx, uint32 txSize)
{
    if ((rxSize > 65536u) || (txSize > 65536u) ||
        ((rxSize != 0u) && (rx == NULL_PTR)) ||
        ((txSize != 0u) && (tx == NULL_PTR)) || (cfg == NULL_PTR) ||
        (cfg->Rx.Count > rxSize) || (cfg->Tx.Count > txSize) ||
        !CanTp_ValidateChannels(cfg) ||
        !valid_endpoints(cfg->RxFrames.Items, cfg->RxFrames.Count) ||
        !valid_endpoints(cfg->TxFrames.Items, cfg->TxFrames.Count)) {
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
        const CanTp_ConnectionType *link = &cfg->Rx.Items[i].Link;
        if (!bind_sdu(cfg, link, TRUE, rx, rxSize)) {
            return FALSE;
        }
        for (uint32 j = 0u; j < i; ++j) {
            const CanTp_ConnectionType *other = &cfg->Rx.Items[j].Link;
            if (!distinct_inputs(cfg, link, FALSE, other, FALSE)) {
                return FALSE;
            }
            /* Serializing the shared confirmation cannot distinguish two
             * identical FC prefixes at the peer. Check the reply handle
             * independently of the incoming data handle.
             * @see SWS_CanTp_00094, SWS_CanTp_00248, SWS_CanTp_00328 */
            if ((link->FcSlot != 0u) && (link->FcSlot == other->FcSlot) &&
                (CanTp_HasPrefix(link->Format) ||
                 CanTp_HasPrefix(other->Format)) &&
                !distinct_pci(link, TRUE, other, TRUE)) {
                return FALSE;
            }
        }
    }
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_ConnectionType *link = &cfg->Tx.Items[i].Link;
        if (!bind_sdu(cfg, link, FALSE, tx, txSize)) {
            return FALSE;
        }
        if (link->FcSlot == 0u) {
            continue;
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

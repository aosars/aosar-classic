/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file tp_routes.h
 * @brief Check local SDU bindings against the host transport peer.
 */
#ifndef AOSAR_TP_ROUTES_H
#define AOSAR_TP_ROUTES_H

#include "check_cantp.h"
#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "PduR_Cfg.h"
#include "CanTp_Cfg.h"
#include "CanTp_Config.h"
#if (COM_RX_TP_COUNT) > 0
#include "Com_RxConfig.h"
#include "PduR_RxConfig.h"
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_TX_TP_COUNT) > 0
#include "Com_TxConfig.h"
#if COM_HAS_TX_METADATA
#include "Platform_Types.h"
#endif /* COM_HAS_TX_METADATA */
#include "PduR_TxConfig.h"
#endif /* (COM_TX_TP_COUNT) > 0 */

/**
 * @brief Check the remaining fields of a zero-length N-SDU binding.
 * @param[in] peer Non-null ECU row borrowed for this check.
 * @retval TRUE The spare row is clear.
 * @retval FALSE A callback, address, frame or flow-control setting remains.
 */
static inline boolean valid_tp_spare(const Aosar_TpBindingType *peer)
{
    return (peer->CallbackId == 0u) && (peer->AddressBytes == 0u) &&
           (peer->FrameBytes == 0u) && (peer->FlowControl == AOSAR_TP_NO_FC);
}

/**
 * @brief Check the single-frame limit and reverse FC direction.
 * @param[in] peer Non-null ECU binding borrowed for this check.
 * @param[in] reverse Required FC direction for a segmented transfer.
 * @retval TRUE A legal frame carries the SDU or has a reverse path.
 * @retval FALSE Invalid frame capacity, missing or misdirected FC.
 */
static inline boolean valid_tp_frame(const Aosar_TpBindingType *peer,
                                     Aosar_TpFcType reverse)
{
    const uint32 bytes = peer->FrameBytes;
    if (!CanTp_ValidCapacity(bytes)) {
        return FALSE;
    }
    /* Extended and both Mixed formats consume a byte before the PCI.
     * The host uses normal addressing for unaddressed SDUs. */
    const boolean prefix =
        (peer->AddressBytes != 0u) && (peer->AddressBytes != 4u);
    return (peer->FlowControl == reverse) ||
           ((peer->FlowControl == AOSAR_TP_NO_FC) &&
            (peer->Length <= CanTp_SfLimit(bytes, prefix)));
}

#if (COM_RX_TP_COUNT) > 0
#if !defined(AOSAR_CANTP_TABLES)
/** @brief Indexed by lower receive N-SDU handle, including unused IDs. */
extern const Aosar_TpBindingType Aosar_TpRxBindings[CANTP_RX_NSDU_COUNT];
#endif /* !defined(AOSAR_CANTP_TABLES) */

/**
 * @brief Check each receive callback and Com destination exactly once.
 * @param[in] peers Non-null ECU table borrowed for this check, one row
 * per lower receive N-SDU handle.
 * @retval TRUE Complete singlecast map with matching SDU layouts.
 * @retval FALSE Missing, shared, misdirected or inconsistent route.
 */
static inline boolean valid_tp_rx(const Aosar_TpBindingType *peers)
{
    boolean assigned[COM_RX_IPDU_COUNT] = { [0] = FALSE };
    uint32 count = 0u;
    for (uint32 i = 0u; i < (CANTP_RX_NSDU_COUNT); ++i) {
        const Aosar_TpBindingType *peer = &peers[i];
        if (peer->Length == 0u) {
            if (!valid_tp_spare(peer)) {
                return FALSE;
            }
            continue;
        }
        if ((peer->CallbackId >= (PDUR_TP_RX_ROUTE_COUNT)) ||
            !valid_tp_frame(peer, AOSAR_TP_TX_FC)) {
            return FALSE;
        }
        const PduR_TpRxRouteType *route = &PduR_TpRxRoutes[peer->CallbackId];
        const PduIdType id = route->ComId;
        if ((id >= (COM_RX_IPDU_COUNT)) || assigned[id]) {
            return FALSE;
        }
        const Com_RxIPduConfigType *ipdu = &Com_RxIPdus[id];
#if COM_HAS_RX_METADATA
        const uint8 width = ipdu->TpAddressLength;
        if (!Com_ValidateTpAddress(TRUE, ipdu->MetaData, width)) {
            return FALSE;
        }
#else
        const uint8 width = 0u;
#endif /* COM_HAS_RX_METADATA */
        if ((ipdu->Layout.Type != COM_TP) ||
            (ipdu->Layout.Length != peer->Length) ||
            (peer->AddressBytes != width) ||
            (route->RequiresMetaData != (width != 0u))) {
            return FALSE;
        }
        assigned[id] = TRUE;
        ++count;
    }
    return (count == (PDUR_TP_RX_ROUTE_COUNT)) && (count == (COM_RX_TP_COUNT));
}
#endif /* (COM_RX_TP_COUNT) > 0 */

#if (COM_TX_TP_COUNT) > 0
#if !defined(AOSAR_CANTP_TABLES)
/** @brief Indexed by lower transmit N-SDU handle, including unused IDs. */
extern const Aosar_TpBindingType Aosar_TpTxBindings[CANTP_TX_NSDU_COUNT];
#endif /* !defined(AOSAR_CANTP_TABLES) */

#if COM_HAS_TX_METADATA
/**
 * @brief Check the default SDU tuple before narrowing 16-bit addresses.
 * @param[in] ipdu Non-null Com TP source borrowed until return.
 * @retval TRUE Each source and target fits one CAN transport address byte.
 * @retval FALSE Missing, malformed or unencodable address.
 * @see ECUC_CanTp_00254, ECUC_CanTp_00255
 */
static inline boolean valid_tp_default(const Com_TxIPduConfigType *ipdu)
{
    const uint8 width = ipdu->TpAddressLength;
    const Com_MetaDataConfigType *item = ipdu->MetaData;
    if (item == NULL_PTR) {
        return width == 0u;
    }
    if ((item->DefaultValue == NULL_PTR) ||
        !Com_ValidateTpAddress(TRUE, item, width)) {
        return FALSE;
    }
    /* Mixed 11 has only N_AE. Extended carries just the target.
     * Normal Fixed and Mixed 29 put the source before the target. */
#if CPU_BYTE_ORDER == LOW_BYTE_FIRST
    const uint32 high = 1u;
#else
    const uint32 high = 0u;
#endif /* CPU_BYTE_ORDER == LOW_BYTE_FIRST */
    const uint8 *bytes = item->DefaultValue->Bytes;
    return (width == 1u) ||
           ((bytes[high] == 0u) && ((width == 2u) || (bytes[high + 2u] == 0u)));
}
#endif /* COM_HAS_TX_METADATA */

/**
 * @brief Follow each Com TP source through the peer and back to Com.
 * @param[in] peers Non-null ECU table borrowed for this check, one row
 * per lower transmit N-SDU handle.
 * @param[in] confirmations Non-null ECU map borrowed for this check,
 * one entry per PduR TP transmit callback.
 * @retval TRUE The enabled and disabled bindings preserve identity.
 * @retval FALSE Invalid source, address, lower binding or callback.
 */
static inline boolean valid_tp_tx(const Aosar_TpBindingType *peers,
                                  const PduIdType *confirmations)
{
    uint32 count = 0u;
    for (uint32 id = 0u; id < (COM_TX_IPDU_COUNT); ++id) {
        const Com_TxIPduConfigType *ipdu = &Com_TxIPdus[id];
        if (ipdu->Layout.Type != COM_TP) {
            continue;
        }
        /* Unsigned subtraction must not wrap for NORMAL handles. */
#if (PDUR_TX_ROUTE_COUNT) > 0u
        if (ipdu->PduRId < (PDUR_TX_ROUTE_COUNT)) {
            return FALSE;
        }
#endif /* (PDUR_TX_ROUTE_COUNT) > 0u */
        const uint32 source = (uint32)ipdu->PduRId - (PDUR_TX_ROUTE_COUNT);
        if (source >= (PDUR_TP_TX_ROUTE_COUNT)) {
            return FALSE;
        }
        const PduR_TpTxRouteType *route = &PduR_TpTxRoutes[source];
        const uint32 destination = route->CanTpId;
        if (destination >= (CANTP_TX_NSDU_COUNT)) {
            return FALSE;
        }
        const Aosar_TpBindingType *peer = &peers[destination];
#if COM_HAS_TX_METADATA
        if (!valid_tp_default(ipdu)) {
            return FALSE;
        }
        const uint8 width = ipdu->TpAddressLength;
#else
        const uint8 width = 0u;
#endif /* COM_HAS_TX_METADATA */
        if ((peer->CallbackId >= (PDUR_TP_TX_ROUTE_COUNT)) ||
            (confirmations[peer->CallbackId] != id) ||
            (peer->Length != ipdu->Layout.Length) ||
            (peer->AddressBytes != width) ||
            (route->RequiresMetaData != (width != 0u)) ||
            !valid_tp_frame(peer, AOSAR_TP_RX_FC)) {
            return FALSE;
        }
        ++count;
    }
    /* A successful round trip proves uniqueness. A nonempty spare row
     * would give another lower N-SDU access to a live callback. */
    uint32 bound = 0u;
    for (uint32 id = 0u; id < (CANTP_TX_NSDU_COUNT); ++id) {
        if (peers[id].Length == 0u) {
            if (!valid_tp_spare(&peers[id])) {
                return FALSE;
            }
        } else {
            ++bound;
        }
    }
    return (count == (PDUR_TP_TX_ROUTE_COUNT)) &&
           (count == (COM_TX_TP_COUNT)) && (count == bound);
}
#endif /* (COM_TX_TP_COUNT) > 0 */

/**
 * @brief Check the projected CanTp maps against Com and PduR.
 * @param[in] cfg Non-null ECU tables borrowed for this check.
 * @note Serial host check. Rebuild both scratch maps on each invocation
 * to keep full 16-bit handle ranges off the stack.
 * @retval TRUE All bindings and timeout cancellation paths agree.
 * @retval FALSE Inconsistent transport, route or cancellation settings.
 */
static inline boolean valid_cantp_routes(const CanTp_ConfigType *cfg)
{
#if (COM_RX_TP_COUNT) > 0
    static Aosar_TpBindingType rx[CANTP_RX_NSDU_COUNT];
    const uint32 rxSize = CANTP_RX_NSDU_COUNT;
#else
    Aosar_TpBindingType *const rx = NULL_PTR;
    const uint32 rxSize = 0u;
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_TX_TP_COUNT) > 0
    static Aosar_TpBindingType tx[CANTP_TX_NSDU_COUNT];
    const uint32 txSize = CANTP_TX_NSDU_COUNT;
#else
    Aosar_TpBindingType *const tx = NULL_PTR;
    const uint32 txSize = 0u;
#endif /* (COM_TX_TP_COUNT) > 0 */
    if (!Aosar_CheckCanTp(cfg, rx, rxSize, tx, txSize)) {
        return FALSE;
    }
#if (COM_RX_TP_COUNT) > 0
    if (!valid_tp_rx(rx)) {
        return FALSE;
    }
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_TX_TP_COUNT) > 0
    if (!valid_tp_tx(tx, PduR_TpTxConfirmations)) {
        return FALSE;
    }
    /* The round trip proves callback and Com indices before use. */
    for (uint32 i = 0u; i < cfg->Tx.Count; ++i) {
        const CanTp_TxNSduType *sdu = &cfg->Tx.Items[i];
        const PduIdType id = PduR_TpTxConfirmations[sdu->Link.CallbackId];
        if (Com_TxIPdus[id].CancelOnTimeout && !sdu->Tc) {
            return FALSE;
        }
    }
#endif /* (COM_TX_TP_COUNT) > 0 */
    return TRUE;
}

#endif /* AOSAR_TP_ROUTES_H */

/* Copyright 2026 AOSAR */
/* SPDX-License-Identifier: Apache-2.0 */

/**
 * @file tp_routes.h
 * @brief Check local SDU bindings against the host transport peer.
 */
#ifndef AOSAR_TP_ROUTES_H
#define AOSAR_TP_ROUTES_H

#include "Com_Config.h"
#include "ComStack_Types.h"
#include "Std_Types.h"
#include "PduR_Cfg.h"
#include "CanTp_Cfg.h"
#if (COM_RX_TP_COUNT) > 0
#include "Com_RxConfig.h"
#include "PduR_RxConfig.h"
#endif /* (COM_RX_TP_COUNT) > 0 */
#if (COM_TX_TP_COUNT) > 0
#include "Com_TxConfig.h"
#include "PduR_TxConfig.h"
#endif /* (COM_TX_TP_COUNT) > 0 */

/** @brief Direction of the reverse flow-control path at the peer. */
typedef enum
{
    AOSAR_TP_NO_FC, /**< Single-frame only, including functional addressing. */
    AOSAR_TP_RX_FC, /**< Receive FC for outgoing data. */
    AOSAR_TP_TX_FC  /**< Send FC for incoming data. */
} Aosar_TpFcType;

/** @brief SDU contract for configuration checks, never a frame route. */
typedef struct
{
    PduIdType CallbackId; /**< PduR callback handle selected by this N-SDU. */
    PduLengthType Length; /**< SDU byte limit. Zero requires a cleared row. */
    uint8 AddressBytes;   /**< Canonical SDU tuple width, zero for normal. */
    uint8 FrameBytes;     /**< Data frame capacity in bytes, including PCI. */
    Aosar_TpFcType FlowControl; /**< Reverse path, independent of CAN ID. */
} Aosar_TpBindingType;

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
    if ((bytes != 8u) && (bytes != 12u) && (bytes != 16u) && (bytes != 20u) &&
        (bytes != 24u) && (bytes != 32u) && (bytes != 48u) && (bytes != 64u)) {
        return FALSE;
    }
    /* Extended and both Mixed formats consume a byte before the PCI.
     * The host uses normal addressing for unaddressed SDUs. */
    const uint32 offset =
        ((peer->AddressBytes == 0u) || (peer->AddressBytes == 4u)) ? 0u : 1u;
    const uint32 pci = (bytes == 8u) ? 1u : 2u;
    return (peer->FlowControl == reverse) ||
           ((peer->FlowControl == AOSAR_TP_NO_FC) &&
            (peer->Length <= (bytes - pci - offset)));
}

#if (COM_RX_TP_COUNT) > 0
/** @brief Indexed by lower receive N-SDU handle, including unused IDs. */
extern const Aosar_TpBindingType Aosar_TpRxBindings[CANTP_RX_NSDU_COUNT];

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
/** @brief Indexed by lower transmit N-SDU handle, including unused IDs. */
extern const Aosar_TpBindingType Aosar_TpTxBindings[CANTP_TX_NSDU_COUNT];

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
        if (route->CanTpId >= (CANTP_TX_NSDU_COUNT)) {
            return FALSE;
        }
        const Aosar_TpBindingType *peer = &peers[route->CanTpId];
#if COM_HAS_TX_METADATA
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

#endif /* AOSAR_TP_ROUTES_H */
